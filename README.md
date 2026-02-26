# Adaptive Real-Time Automotive Sensor Kernel Module

A sophisticated Linux Kernel Module simulating a real-time automotive sensor driver, designed to handle high-frequency interrupt workloads under strict deadline constraints safely.

This project was built to explore and resolve the challenges of scheduling real-time tasks within the Linux Kernel, dealing with unbounded queues, handling backpressure, and intelligently scaling power consumption without missing critical safety deadlines (like automotive braking sensors).

## Key Features

1. **Bounded Queue & Intelligent Load Shedding**
   * Preemptively protects system memory by enforcing a strict `MAX_QUEUE_DEPTH`.
   * When the queue is full and a high-priority packet arrives (e.g., safety-critical sensor data), the driver scans the queue and drops the lowest priority packet to ensure the critical deadline is met. Returns `-EBUSY` to userspace otherwise to apply backpressure.

2. **Multi-Worker Parallel Processing Architecture**
   * Avoids the standard single-thread bottleneck by utilizing a configurable pool of `kthread` workers.
   * Leverages `kthread_bind()` to pin individual workers to specific CPU cores, maximizing L1/L2 cache locality and minimizing costly context-switching latency for deterministic real-time execution.
   * Utilizes exclusive wait queues (`wait_event_interruptible_exclusive`) to prevent thundering herd wakeups.

3. **Dynamic ADAPTIVE & POWER_SAVER Modes**
   * **PERFORMANCE:** Processes packets immediately with zero sleep logic for minimal latency.
   * **POWER_SAVER:** Uses an adaptive micro-batching mechanism to sleep and process packets in small bursts, saving power while continuing to meet 1000Hz deadlines perfectly.
   * **ADAPTIVE:** Implements dual-threshold hysteresis. Automatically scales up to performance mode if queue depth spikes or miss rates increase, and scales back down when load stabilizes—preventing detrimental frequency oscillation.

4. **Robust SysFs & ProcFs Instrumentation**
   * Exposes granular real-time metrics safely via `/proc/rt_sensor_stats`, including total compute time, dropped packets categorized by priority (High/Med/Low), and individual worker thread CPU execution times.
   * Utilizes atomic `sysfs_create_group` for safe module initialization and generic interfaces (`/sys/class/rt_sensor_class/rt_sensor/mode`).

## Performance Results

Tested under a simulated load of 5,000 packets per second at 1000 Hz:

| Mode | Processed | Deadline Miss Rate | Load Shedding / Dropped |
|---|---|---|---|
| **PERFORMANCE** | 5000 / 5000 | 0.00% | 0 |
| **POWER_SAVER** | 5000 / 5000 | 0.00% | 0 |
| **ADAPTIVE** | 5000 / 5000 | < 0.05% | 0 |

Under a 10x parallel stress test (queue hammering), the module successfully bounded the queue at 1000 depth, shed low-priority infotainment data, and successfully processed 100% of high-priority packets.

## How to Try It Out

### Prerequisites
* A Linux environment (or WSL2).
* Kernel build dependencies (`build-essential`, `flex`, `bison`, `libelf-dev`, etc.).
* Kernel headers for your specific kernel version.

### 1. Build the Kernel Module
Navigate to the `kernel` directory and run `make`:
```bash
cd kernel
make
```
*(Note for WSL2 users: You may need to compile the Microsoft WSL2 Kernel to generate `Module.symvers`, or build via `make KBUILD_MODPOST_WARN=1` to ignore missing dependencies).*

### 2. Load the Module
Insert the newly compiled kernel module:
```bash
sudo insmod rt_sensor_core.ko
```
Verify the module is loaded and sysfs is exposed:
```bash
lsmod | grep rt_sensor
ls -la /sys/class/rt_sensor_class/rt_sensor/
```

### 3. Run the Benchmarks
Navigate to the `user_space` directory and execute the benchmarking script (requires `sudo` to alter the sysfs mode attributes):
```bash
cd ../user_space
sudo ./run_benchmarks.sh
```

### 4. Inspect Real-Time Statistics
Read the detailed kernel instrumentation via procfs:
```bash
cat /proc/rt_sensor_stats
```

### 5. Cleanup
Remove the kernel module when finished:
```bash
sudo rmmod rt_sensor_core
```
