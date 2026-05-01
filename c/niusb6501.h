#ifndef NIUSB6501_H
#define NIUSB6501_H

#include <stddef.h>

typedef struct niusb6501_device niusb6501_device;
typedef struct niusb6501_handle niusb6501_handle;

extern int niusb6501_init(void);
extern void niusb6501_exit(void);

extern size_t niusb6501_list_devices(niusb6501_device *devices[], size_t size);
extern void niusb6501_free_device_list(niusb6501_device *devices[], size_t count);

extern niusb6501_handle *niusb6501_open_device(niusb6501_device *device);
extern int niusb6501_close_device(niusb6501_handle *handle);

extern int niusb6501_start_counter(niusb6501_handle *handle);
extern int niusb6501_stop_counter(niusb6501_handle *handle);
extern int niusb6501_read_counter(niusb6501_handle *handle, unsigned long *value);
extern int niusb6501_write_counter(niusb6501_handle *handle, unsigned long value);

extern int niusb6501_read_port(niusb6501_handle *handle, unsigned char port, unsigned char *value);
extern int niusb6501_write_port(niusb6501_handle *handle, unsigned char port, unsigned char value);
extern int niusb6501_set_io_mode(niusb6501_handle *handle, unsigned char port0, unsigned char port1, unsigned char port2);

extern const char *niusb6501_strerror(int err);

#endif
