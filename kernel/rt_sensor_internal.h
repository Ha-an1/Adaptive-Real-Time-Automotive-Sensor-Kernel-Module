#ifndef _RT_SENSOR_INTERNAL_H
#define _RT_SENSOR_INTERNAL_H

#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/ktime.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>
#include <linux/wait.h>
#include <linux/hrtimer.h>
#include <linux/kthread.h>
#include <linux/fs.h>

#include "rt_sensor.h"

/* Configurable Constants */
#define RT_SENSOR_MAX_QUEUE_DEPTH 1000

#define RT_SENSOR_NUM_WORKERS 4

/* Statistics struct */
struct rt_sensor_stats {
    atomic64_t requests_processed;
    atomic64_t deadlines_met;
    atomic64_t deadlines_missed;
    atomic64_t total_compute_time_ns;
    
    /* Dropped packets tracking */
    atomic64_t dropped_prio_high;
    atomic64_t dropped_prio_med;
    atomic64_t dropped_prio_low;
    
    /* Per-worker CPU time tracking */
    atomic64_t worker_cpu_time_ns[RT_SENSOR_NUM_WORKERS];
};

/* Internal Request struct representing an enqueued packet */
struct rt_sensor_request {
    struct list_head list;
    struct rt_sensor_packet packet;
    u64 enqueue_time;
};

/* Main Device struct */
struct rt_sensor_dev {
    dev_t dev_num;
    struct cdev cdev;
    struct class *class;
    struct device *device;
    
    /* Queue */
    struct list_head req_queue;
    spinlock_t queue_lock;
    int queue_depth;
    
    /* Scheduling/Worker */
    struct task_struct *workers[RT_SENSOR_NUM_WORKERS];
    wait_queue_head_t worker_wait;
    struct hrtimer timer;
    
    /* State */
    enum rt_sensor_mode mode;
    enum rt_freq_state freq;
    
    /* Stats */
    struct rt_sensor_stats stats;
};

/* External references (defined in other files) */
extern struct rt_sensor_dev *sensor_dev;

/* Queue API */
void rt_sensor_queue_init(struct rt_sensor_dev *dev);
int rt_sensor_enqueue(struct rt_sensor_dev *dev, struct rt_sensor_packet *pkt);
struct rt_sensor_request *rt_sensor_dequeue(struct rt_sensor_dev *dev);
void rt_sensor_queue_cleanup(struct rt_sensor_dev *dev);

/* Worker API */
int rt_sensor_worker_init(struct rt_sensor_dev *dev);
void rt_sensor_worker_cleanup(struct rt_sensor_dev *dev);
void rt_sensor_trigger_worker(struct rt_sensor_dev *dev);

#endif /* _RT_SENSOR_INTERNAL_H */
