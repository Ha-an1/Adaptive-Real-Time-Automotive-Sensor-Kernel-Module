#include <linux/kthread.h>
#include <linux/delay.h>
#include <linux/wait.h>
#include <linux/sched.h>
#include "rt_sensor_internal.h"

static void simulate_workload(struct rt_sensor_dev *dev, struct rt_sensor_request *req)
{
    u64 start, now;
    /* Simulate CPU intensity mapping compute_load to microseconds */
    u64 target_ns = req->packet.compute_load * 1000ULL; 
    
    start = ktime_get_ns();
    do {
        /* Busy wait CPU bound loop */
        now = ktime_get_ns();
        cpu_relax();
    } while ((now - start) < target_ns);

    /* Simulated DVFS logic for LOW frequency: inject artificial delay */
    if (dev->freq == RT_FREQ_LOW) {
        ndelay(target_ns / 2); /* 50% performance penalty modeled via delay */
    }
}

struct worker_data {
    struct rt_sensor_dev *dev;
    int worker_id;
};

static void process_request(struct worker_data *wdata, struct rt_sensor_request *req)
{
    struct rt_sensor_dev *dev = wdata->dev;
    u64 completion_time;
    u64 deadline_time = req->packet.timestamp + req->packet.deadline;
    u64 start_process_time;
    u64 duration;

    start_process_time = ktime_get_ns();
    
    simulate_workload(dev, req);

    completion_time = ktime_get_ns();
    duration = completion_time - start_process_time;
    
    atomic64_inc(&dev->stats.requests_processed);
    atomic64_add(duration, &dev->stats.total_compute_time_ns);
    atomic64_add(duration, &dev->stats.worker_cpu_time_ns[wdata->worker_id]);

    if (completion_time <= deadline_time) {
        atomic64_inc(&dev->stats.deadlines_met);
    } else {
        atomic64_inc(&dev->stats.deadlines_missed);
    }
    
    kfree(req);
}

static int worker_thread_fn(void *data)
{
    struct worker_data *wdata = (struct worker_data *)data;
    struct rt_sensor_dev *dev = wdata->dev;
    struct rt_sensor_request *req;

    while (!kthread_should_stop()) {
        /* Mode dependent behaviors (Hysteresis & Batching) */
        if (dev->mode == RT_MODE_POWER_SAVER) {
            /* Adaptive Batching: sleep short bursts, wake up if queue hits threshold */
            if (dev->queue_depth < 10) {
                usleep_range(1000, 2000); 
            }
        } else if (dev->mode == RT_MODE_ADAPTIVE) {
            /* Hysteresis for Dynamic Frequency Scaling */
            u64 total_processed = atomic64_read(&dev->stats.requests_processed);
            u64 missed = atomic64_read(&dev->stats.deadlines_missed);
            u64 miss_rate = (total_processed > 0) ? ((missed * 100) / total_processed) : 0;
            
            if (dev->queue_depth > 500 || miss_rate > 10) {
                dev->freq = RT_FREQ_HIGH;
            } else if (dev->queue_depth < 100 && miss_rate < 2) {
                dev->freq = RT_FREQ_LOW;
                usleep_range(500, 1000);
            }
        }

        req = rt_sensor_dequeue(dev);
        if (req) {
            process_request(wdata, req);
        } else {
            /* Wait for work queue event. Exclusive wait to avoid the thundering herd problem. */
            wait_event_interruptible_exclusive(dev->worker_wait, dev->queue_depth > 0 || kthread_should_stop());
        }
    }
    
    kfree(wdata);
    return 0;
}

void rt_sensor_trigger_worker(struct rt_sensor_dev *dev)
{
    if (waitqueue_active(&dev->worker_wait)) {
        /* Wake up one exclusive waiter rather than all to prevent herd */
        wake_up_interruptible(&dev->worker_wait);
    }
}

int rt_sensor_worker_init(struct rt_sensor_dev *dev)
{
    int i;
    struct worker_data *wdata;
    int online_cpus = num_online_cpus();

    init_waitqueue_head(&dev->worker_wait);
    
    for (i = 0; i < RT_SENSOR_NUM_WORKERS; i++) {
        atomic64_set(&dev->stats.worker_cpu_time_ns[i], 0);

        wdata = kmalloc(sizeof(*wdata), GFP_KERNEL);
        if (!wdata) return -ENOMEM;
        wdata->dev = dev;
        wdata->worker_id = i;

        dev->workers[i] = kthread_create(worker_thread_fn, wdata, "rt_sensor_w_%d", i);
        if (IS_ERR(dev->workers[i])) {
            pr_err("rt_sensor: Failed to create worker thread %d\n", i);
            kfree(wdata);
            return PTR_ERR(dev->workers[i]);
        }
        
        /* Bind to a specific CPU core round-robin. 
         * Important for cache locality and predictable real-time execution. */
        kthread_bind(dev->workers[i], i % online_cpus);
        
        /* Request elevated priority for the worker thread */
        sched_set_fifo(dev->workers[i]);
        wake_up_process(dev->workers[i]);
    }
    
    return 0;
}

void rt_sensor_worker_cleanup(struct rt_sensor_dev *dev)
{
    int i;
    for (i = 0; i < RT_SENSOR_NUM_WORKERS; i++) {
        if (dev->workers[i]) {
            kthread_stop(dev->workers[i]);
            dev->workers[i] = NULL;
        }
    }
}
