# SPDX-License-Identifier: MIT
obj-m += mifs_raw.o

KDIR ?= /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)
OUT ?= $(PWD)/build

all:
	$(MAKE) -C $(KDIR) M=$(PWD) MO=$(OUT) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) MO=$(OUT) clean
	rm -rf $(OUT)

.PHONY: all clean
