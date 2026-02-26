#!/bin/bash

if [ "$EUID" -ne 0 ]; then
  echo "Please run as root to set sysfs attributes."
  exit 1
fi

echo "Compiling benchmark tool..."
gcc -O2 benchmark_rt_sensor.c -o benchmark_rt_sensor

echo "Starting stress test in ADAPTIVE_MODE (2)..."
echo 2 > /sys/kernel/rt_sensor/mode

# Spawn 10 concurrent clients submitting 10k packets at 5000Hz
for i in {1..10}; do
    ./benchmark_rt_sensor 10000 5000 2 &
    PIDS[$i]=$!
done

echo "Waiting for all clients to finish..."
for pid in ${PIDS[*]}; do
    wait $pid
done

echo "Stress test complete."
echo "Final stats:"
cat /proc/rt_sensor_stats
