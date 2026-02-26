#!/bin/bash
set -e

if [ "$EUID" -ne 0 ]; then
  echo "Please run as root"
  exit 1
fi

echo "Compiling benchmark tool..."
gcc -O2 benchmark_rt_sensor.c -o benchmark_rt_sensor

RESULTS_FILE="results.csv"
echo "Mode,TargetRate(Hz),MissRate(%)" > $RESULTS_FILE

# 0 = PERFORMANCE, 1 = POWER_SAVER, 2 = ADAPTIVE
for mode in 0 1 2; do
    echo "=========================================="
    echo "Testing Mode $mode"
    echo $mode > /sys/class/rt_sensor_class/rt_sensor/mode
    
    # Read stats before
    before_processed=$(awk '/requests_processed/ {print $2}' /proc/rt_sensor_stats)
    before_missed=$(awk '/deadlines_missed/ {print $2}' /proc/rt_sensor_stats)
    
    echo "Running benchmark..."
    # Measure total wall-clock execution time instead of hardware perf events,
    # as perf requires kernel-specific compiled tools often missing in WSL.
    time ./benchmark_rt_sensor 5000 1000 $mode
        
    # Read stats after
    after_processed=$(awk '/requests_processed/ {print $2}' /proc/rt_sensor_stats)
    after_missed=$(awk '/deadlines_missed/ {print $2}' /proc/rt_sensor_stats)
    
    delta_processed=$((after_processed - before_processed))
    delta_missed=$((after_missed - before_missed))
    
    if [ $delta_processed -gt 0 ]; then
        miss_rate=$(echo "scale=4; ($delta_missed / $delta_processed) * 100" | bc)
    else
        miss_rate=0
    fi
    
    echo "$mode,1000,$miss_rate" >> $RESULTS_FILE
    echo "Mode $mode: Processed $delta_processed packets, Miss Rate: $miss_rate%"
done

echo "=========================================="
echo "Benchmarks complete. Results saved to $RESULTS_FILE."
