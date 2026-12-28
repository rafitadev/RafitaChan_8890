#
# USB peripheral controller drivers
#
subdir-ccflags-$(CONFIG_USB_GADGET_DEBUG)	:= -DDEBUG
subdir-ccflags-$(CONFIG_USB_GADGET_VERBOSE)	+= -DVERBOSE_DEBUG
ccflags-y				+= -I$(srctree)/drivers/usb/gadget/udc

obj-$(CONFIG_USB_LIBCOMPOSITE)	+= libcomposite.o
libcomposite-y			:= usbstring.o config.o epautoconf.o
libcomposite-y			+= composite.o functions.o configfs.o u_f.o

g_android-y			:= android.o

obj-$(CONFIG_USB_GADGET)	+= udc/ function/ legacy/

obj-$(CONFIG_USB_G_ANDROID)	+= g_android.o

# f_fs.c (included by android.c) uses GCC variable-length arrays in structs
$(obj)/android.o: override CC = $(CROSS_COMPILE)gcc
$(obj)/android.o: KBUILD_CFLAGS := $(filter-out -Qunused-arguments -mno-global-merge --param=allow-store-data-races=0,$(KBUILD_CFLAGS))
$(obj)/android.o: KBUILD_CPPFLAGS := $(filter-out -Qunused-arguments,$(KBUILD_CPPFLAGS))
