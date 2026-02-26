#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/uaccess.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/version.h>

#include "rt_sensor_internal.h"

#define DRIVER_NAME "rt_sensor"
#define CLASS_NAME  "rt_sensor_class"

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Antigravity");
MODULE_DESCRIPTION("Real-Time Adaptive Automotive Sensor Simulation Driver");

struct rt_sensor_dev *sensor_dev = NULL;
static struct proc_dir_entry *proc_entry = NULL;

/* --- File Operations --- */
static int dev_open(struct inode *inodep, struct file *filep)
{
    pr_info("rt_sensor: Device opened\n");
    return 0;
}

static int dev_release(struct inode *inodep, struct file *filep)
{
    pr_info("rt_sensor: Device closed\n");
    return 0;
}

static ssize_t dev_read(struct file *filep, char *buffer, size_t len, loff_t *offset)
{
    return 0;
}

static ssize_t dev_write(struct file *filep, const char *buffer, size_t len, loff_t *offset)
{
    struct rt_sensor_packet pkt;
    
    if (len != sizeof(struct rt_sensor_packet)) {
        pr_err("rt_sensor: Invalid packet size\n");
        return -EINVAL;
    }

    if (copy_from_user(&pkt, buffer, len)) {
        return -EFAULT;
    }

    if (rt_sensor_enqueue(sensor_dev, &pkt) == 0) {
        rt_sensor_trigger_worker(sensor_dev);
        return len;
    }
    
    return -ENOMEM;
}

static long dev_ioctl(struct file *filep, unsigned int cmd, unsigned long arg)
{
    int val;
    
    switch(cmd) {
        case RT_SENSOR_IOC_SET_MODE:
            if (copy_from_user(&val, (int __user *)arg, sizeof(int)))
                return -EFAULT;
            if (val < RT_MODE_PERFORMANCE || val > RT_MODE_ADAPTIVE)
                return -EINVAL;
            sensor_dev->mode = val;
            pr_info("rt_sensor: Mode set to %d\n", val);
            break;
            
        case RT_SENSOR_IOC_GET_MODE:
            val = sensor_dev->mode;
            if (copy_to_user((int __user *)arg, &val, sizeof(int)))
                return -EFAULT;
            break;

        case RT_SENSOR_IOC_SET_FREQ:
            if (copy_from_user(&val, (int __user *)arg, sizeof(int)))
                return -EFAULT;
            if (val < RT_FREQ_LOW || val > RT_FREQ_HIGH)
                return -EINVAL;
            sensor_dev->freq = val;
            pr_info("rt_sensor: Freq set to %d\n", val);
            break;
            
        case RT_SENSOR_IOC_GET_FREQ:
            val = sensor_dev->freq;
            if (copy_to_user((int __user *)arg, &val, sizeof(int)))
                return -EFAULT;
            break;

        default:
            return -ENOTTY;
    }
    return 0;
}

static struct file_operations fops = {
    .owner = THIS_MODULE,
    .open = dev_open,
    .release = dev_release,
    .read = dev_read,
    .write = dev_write,
    .unlocked_ioctl = dev_ioctl,
};

/* --- Procfs --- */
static int proc_show_stats(struct seq_file *m, void *v)
{
    int i;
    seq_printf(m, "requests_processed: %llu\n", atomic64_read(&sensor_dev->stats.requests_processed));
    seq_printf(m, "deadlines_met: %llu\n", atomic64_read(&sensor_dev->stats.deadlines_met));
    seq_printf(m, "deadlines_missed: %llu\n", atomic64_read(&sensor_dev->stats.deadlines_missed));
    seq_printf(m, "total_compute_time_ns: %llu\n", atomic64_read(&sensor_dev->stats.total_compute_time_ns));
    seq_printf(m, "queue_depth: %d\n", sensor_dev->queue_depth);
    
    seq_printf(m, "\nDropped Packets:\n");
    seq_printf(m, "  High Priority: %llu\n", atomic64_read(&sensor_dev->stats.dropped_prio_high));
    seq_printf(m, "  Med  Priority: %llu\n", atomic64_read(&sensor_dev->stats.dropped_prio_med));
    seq_printf(m, "  Low  Priority: %llu\n", atomic64_read(&sensor_dev->stats.dropped_prio_low));
    
    seq_printf(m, "\nWorker CPU Time (ns):\n");
    for (i = 0; i < RT_SENSOR_NUM_WORKERS; i++) {
        seq_printf(m, "  Worker %d: %llu\n", i, atomic64_read(&sensor_dev->stats.worker_cpu_time_ns[i]));
    }
    
    return 0;
}

static int proc_open(struct inode *inode, struct file *file)
{
    return single_open(file, proc_show_stats, NULL);
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5,6,0)
static const struct proc_ops proc_fops = {
    .proc_open = proc_open,
    .proc_read = seq_read,
    .proc_lseek = seq_lseek,
    .proc_release = single_release,
};
#else
static const struct file_operations proc_fops = {
    .owner = THIS_MODULE,
    .open = proc_open,
    .read = seq_read,
    .llseek = seq_lseek,
    .release = single_release,
};
#endif

/* --- Sysfs --- */
static ssize_t mode_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "%d\n", sensor_dev->mode);
}

static ssize_t mode_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int val;
    if (kstrtoint(buf, 10, &val) < 0) return -EINVAL;
    if (val < RT_MODE_PERFORMANCE || val > RT_MODE_ADAPTIVE) return -EINVAL;
    sensor_dev->mode = val;
    return count;
}
static DEVICE_ATTR(mode, S_IRUGO | S_IWUSR, mode_show, mode_store);

static ssize_t freq_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "%d\n", sensor_dev->freq);
}

static ssize_t freq_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int val;
    if (kstrtoint(buf, 10, &val) < 0) return -EINVAL;
    if (val < RT_FREQ_LOW || val > RT_FREQ_HIGH) return -EINVAL;
    sensor_dev->freq = val;
    return count;
}
static DEVICE_ATTR(freq, S_IRUGO | S_IWUSR, freq_show, freq_store);

static struct attribute *sensor_attrs[] = {
    &dev_attr_mode.attr,
    &dev_attr_freq.attr,
    NULL,
};

static const struct attribute_group sensor_attr_group = {
    .attrs = sensor_attrs,
};

/* --- Module Init / Exit --- */
static int __init rt_sensor_init(void)
{
    int ret;
    struct device *dev_ret;

    pr_info("rt_sensor: Initializing\n");

    sensor_dev = kzalloc(sizeof(struct rt_sensor_dev), GFP_KERNEL);
    if (!sensor_dev) return -ENOMEM;

    sensor_dev->mode = RT_MODE_PERFORMANCE;
    sensor_dev->freq = RT_FREQ_HIGH;
    atomic64_set(&sensor_dev->stats.requests_processed, 0);
    atomic64_set(&sensor_dev->stats.deadlines_met, 0);
    atomic64_set(&sensor_dev->stats.deadlines_missed, 0);
    atomic64_set(&sensor_dev->stats.total_compute_time_ns, 0);
    atomic64_set(&sensor_dev->stats.dropped_prio_high, 0);
    atomic64_set(&sensor_dev->stats.dropped_prio_med, 0);
    atomic64_set(&sensor_dev->stats.dropped_prio_low, 0);

    rt_sensor_queue_init(sensor_dev);
    
    if (rt_sensor_worker_init(sensor_dev) < 0) {
        kfree(sensor_dev);
        return -ENOMEM;
    }

    ret = alloc_chrdev_region(&sensor_dev->dev_num, 0, 1, DRIVER_NAME);
    if (ret < 0) goto err_worker;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6,4,0)
    sensor_dev->class = class_create(CLASS_NAME);
#else
    sensor_dev->class = class_create(THIS_MODULE, CLASS_NAME);
#endif
    if (IS_ERR(sensor_dev->class)) {
        ret = PTR_ERR(sensor_dev->class);
        goto err_chrdev;
    }

    cdev_init(&sensor_dev->cdev, &fops);
    sensor_dev->cdev.owner = THIS_MODULE;
    ret = cdev_add(&sensor_dev->cdev, sensor_dev->dev_num, 1);
    if (ret < 0) goto err_class;

    dev_ret = device_create(sensor_dev->class, NULL, sensor_dev->dev_num, NULL, DRIVER_NAME);
    if (IS_ERR(dev_ret)) {
        ret = PTR_ERR(dev_ret);
        goto err_cdev;
    }
    sensor_dev->device = dev_ret;

    ret = sysfs_create_group(&sensor_dev->device->kobj, &sensor_attr_group);
    if (ret) {
        pr_err("rt_sensor: Failed to create sysfs group\n");
        goto err_device;
    }

    proc_entry = proc_create("rt_sensor_stats", 0444, NULL, &proc_fops);

    pr_info("rt_sensor: Initialized successfully\n");
    return 0;

err_device:
    device_destroy(sensor_dev->class, sensor_dev->dev_num);
err_cdev:
    cdev_del(&sensor_dev->cdev);
err_class:
    class_destroy(sensor_dev->class);
err_chrdev:
    unregister_chrdev_region(sensor_dev->dev_num, 1);
err_worker:
    rt_sensor_worker_cleanup(sensor_dev);
    rt_sensor_queue_cleanup(sensor_dev);
    kfree(sensor_dev);
    return ret;
}

static void __exit rt_sensor_exit(void)
{
    pr_info("rt_sensor: Exiting\n");

    if (proc_entry) proc_remove(proc_entry);
    
    sysfs_remove_group(&sensor_dev->device->kobj, &sensor_attr_group);

    device_destroy(sensor_dev->class, sensor_dev->dev_num);
    cdev_del(&sensor_dev->cdev);
    class_destroy(sensor_dev->class);
    unregister_chrdev_region(sensor_dev->dev_num, 1);

    rt_sensor_worker_cleanup(sensor_dev);
    rt_sensor_queue_cleanup(sensor_dev);

    kfree(sensor_dev);
}

module_init(rt_sensor_init);
module_exit(rt_sensor_exit);
