#include <linux/slab.h>
#include <linux/ktime.h>
#include "rt_sensor_internal.h"

void rt_sensor_queue_init(struct rt_sensor_dev *dev)
{
    INIT_LIST_HEAD(&dev->req_queue);
    spin_lock_init(&dev->queue_lock);
    dev->queue_depth = 0;
}

/* Compare requests to maintain strict priority order:
 * 1. Earliest deadline first
 * 2. Higher priority class (lower enum value)
 * 3. Earliest arrival (enqueue_time)
 */
static int compare_requests(struct rt_sensor_request *a, struct rt_sensor_request *b)
{
    if (a->packet.deadline < b->packet.deadline) return -1;
    if (a->packet.deadline > b->packet.deadline) return 1;

    if (a->packet.priority < b->packet.priority) return -1;
    if (a->packet.priority > b->packet.priority) return 1;

    if (a->enqueue_time < b->enqueue_time) return -1;
    if (a->enqueue_time > b->enqueue_time) return 1;

    return 0;
}

static void increment_dropped_stat(struct rt_sensor_dev *dev, int prio)
{
    switch (prio) {
        case RT_PRIO_HIGH: atomic64_inc(&dev->stats.dropped_prio_high); break;
        case RT_PRIO_MEDIUM: atomic64_inc(&dev->stats.dropped_prio_med); break;
        case RT_PRIO_LOW: atomic64_inc(&dev->stats.dropped_prio_low); break;
    }
}

int rt_sensor_enqueue(struct rt_sensor_dev *dev, struct rt_sensor_packet *pkt)
{
    struct rt_sensor_request *req, *worst_req;
    struct list_head *pos;
    struct rt_sensor_request *entry;

    spin_lock_bh(&dev->queue_lock);

    /* Enforce Bounded Queue constraints */
    if (dev->queue_depth >= RT_SENSOR_MAX_QUEUE_DEPTH) {
        /* Bounded Queue full. Determine if we can shed load to accept this packet.
         * Only accept if the incoming packet is higher priority than something in the queue.
         */
        if (list_empty(&dev->req_queue)) {
            spin_unlock_bh(&dev->queue_lock);
            return -EBUSY; /* Should theoretically not happen if depth > 0 */
        }

        /* The tail of the queue generally holds the lowest priority/latest deadline items.
         * We specifically want to drop the lowest priority item. Scanning backward 
         * ensures we find the lowest priority (highest enum value). */
        worst_req = NULL;
        list_for_each_prev(pos, &dev->req_queue) {
            entry = list_entry(pos, struct rt_sensor_request, list);
            if (entry->packet.priority > pkt->priority) {
                worst_req = entry;
                break;
            }
        }

        if (worst_req) {
            /* We found a lower priority packet to drop */
            increment_dropped_stat(dev, worst_req->packet.priority);
            list_del(&worst_req->list);
            kfree(worst_req);
            dev->queue_depth--;
        } else {
            /* Cannot shed load. The queue is full of equal or higher priority packets.
             * Reject the incoming packet.
             */
            increment_dropped_stat(dev, pkt->priority);
            spin_unlock_bh(&dev->queue_lock);
            return -EBUSY;
        }
    }

    /* We have room (either natively or through shedding). Enqueue req. */
    req = kmalloc(sizeof(*req), GFP_ATOMIC);
    if (!req) {
        spin_unlock_bh(&dev->queue_lock);
        return -ENOMEM;
    }

    req->packet = *pkt;
    req->enqueue_time = ktime_get_ns();
    
    list_for_each(pos, &dev->req_queue) {
        entry = list_entry(pos, struct rt_sensor_request, list);
        if (compare_requests(req, entry) < 0) {
            break;
        }
    }
    
    list_add_tail(&req->list, pos);
    dev->queue_depth++;

    spin_unlock_bh(&dev->queue_lock);
    return 0;
}

struct rt_sensor_request *rt_sensor_dequeue(struct rt_sensor_dev *dev)
{
    struct rt_sensor_request *req = NULL;

    spin_lock_bh(&dev->queue_lock);
    if (!list_empty(&dev->req_queue)) {
        req = list_first_entry(&dev->req_queue, struct rt_sensor_request, list);
        list_del(&req->list);
        dev->queue_depth--;
    }
    spin_unlock_bh(&dev->queue_lock);

    return req;
}

void rt_sensor_queue_cleanup(struct rt_sensor_dev *dev)
{
    struct rt_sensor_request *req, *tmp;

    spin_lock_bh(&dev->queue_lock);
    list_for_each_entry_safe(req, tmp, &dev->req_queue, list) {
        list_del(&req->list);
        kfree(req);
    }
    dev->queue_depth = 0;
    spin_unlock_bh(&dev->queue_lock);
}
