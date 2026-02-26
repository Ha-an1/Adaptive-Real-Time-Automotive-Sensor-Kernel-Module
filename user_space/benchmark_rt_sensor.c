#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <time.h>
#include <stdint.h>
#include <string.h>

#include "../kernel/rt_sensor.h"

#define DEVICE_PATH "/dev/rt_sensor"

uint64_t get_time_ns() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + ts.tv_nsec;
}

int main(int argc, char **argv) {
    int fd;
    int num_packets = 1000;
    int mode = 0; // PERFORMANCE Default
    int rate_hz = 100;

    if (argc > 1) num_packets = atoi(argv[1]);
    if (argc > 2) rate_hz = atoi(argv[2]);
    if (argc > 3) mode = atoi(argv[3]);

    fd = open(DEVICE_PATH, O_RDWR);
    if (fd < 0) {
        perror("Failed to open /dev/rt_sensor");
        return -1;
    }

    if (ioctl(fd, RT_SENSOR_IOC_SET_MODE, &mode) < 0) {
        perror("Failed to set mode");
    }

    printf("Starting benchmark: %d packets at %d Hz in mode %d\n", num_packets, rate_hz, mode);
    
    struct rt_sensor_packet pkt;
    uint64_t interval_ns = 1000000000ULL / rate_hz;

    for (int i = 0; i < num_packets; i++) {
        pkt.timestamp = get_time_ns();
        
        // Mixed priority loads based on index
        if (i % 10 == 0) {
            pkt.priority = RT_PRIO_HIGH;
            pkt.deadline = 10000000ULL; // 10ms for safety-critical brakes
            pkt.compute_load = 5000;    // heavy compute requirement
        } else if (i % 3 == 0) {
            pkt.priority = RT_PRIO_MEDIUM;
            pkt.deadline = 50000000ULL; // 50ms for navigation
            pkt.compute_load = 2000;
        } else {
            pkt.priority = RT_PRIO_LOW;
            pkt.deadline = 200000000ULL; // 200ms for infotainment
            pkt.compute_load = 500;
        }

        if (write(fd, &pkt, sizeof(pkt)) < 0) {
            perror("Write failed");
        }

        uint64_t end = get_time_ns();
        uint64_t elapsed = end - pkt.timestamp;
        
        // Throttle to target rate
        if (elapsed < interval_ns) {
            usleep((interval_ns - elapsed) / 1000);
        }
    }

    close(fd);
    printf("Benchmark complete. Consult /proc/rt_sensor_stats for metrics.\n");
    return 0;
}
