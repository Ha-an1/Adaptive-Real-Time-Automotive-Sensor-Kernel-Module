obj-m += rt_sensor_core.o
rt_sensor_core-objs := rt_sensor_main.o rt_sensor_queue.o rt_sensor_worker.o

# Point to build directory of the running kernel
KDIR ?= /lib/modules/$(shell uname -r)/build

all:
	make -C $(KDIR) M=$(PWD) modules

clean:
	make -C $(KDIR) M=$(PWD) clean
