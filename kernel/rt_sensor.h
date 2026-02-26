#ifndef _RT_SENSOR_H
#define _RT_SENSOR_H

#include <linux/ioctl.h>
#include <linux/types.h>

/* Operating Modes */
enum rt_sensor_mode {
    RT_MODE_PERFORMANCE = 0,
    RT_MODE_POWER_SAVER,
    RT_MODE_ADAPTIVE
};

/* Frequency States (Simulated DVFS) */
enum rt_freq_state {
    RT_FREQ_LOW = 0,
    RT_FREQ_HIGH
};

/* Priority Levels */
enum rt_priority {
    RT_PRIO_HIGH = 0,   /* Safety-critical (e.g., braking) */
    RT_PRIO_MEDIUM,     /* Navigation */
    RT_PRIO_LOW         /* Infotainment */
};

/* Sensor Workload Packet */
struct rt_sensor_packet {
    __u64 timestamp;        /* timestamp in ns */
    __u64 deadline;         /* deadline in ns (relative to timestamp) */
    __u32 priority;         /* enum rt_priority */
    __u32 compute_load;     /* simulated compute intensity */
};

/* IOCTL Definitions */
#define RT_SENSOR_MAGIC 'R'

#define RT_SENSOR_IOC_SET_MODE _IOW(RT_SENSOR_MAGIC, 1, int)
#define RT_SENSOR_IOC_GET_MODE _IOR(RT_SENSOR_MAGIC, 2, int)

#define RT_SENSOR_IOC_SET_FREQ _IOW(RT_SENSOR_MAGIC, 3, int)
#define RT_SENSOR_IOC_GET_FREQ _IOR(RT_SENSOR_MAGIC, 4, int)

#endif /* _RT_SENSOR_H */
