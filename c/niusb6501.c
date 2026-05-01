#include <stdio.h>
#include <string.h>
#include <errno.h>

#include <libusb-1.0/libusb.h>

#include "niusb6501.h"

#define VENDOR_ID	0x3923
#define PRODUCT_ID	0x718a

#define EP_IN	0x81
#define EP_OUT	0x01

#define INTERFACE_NUMBER	0
#define TIMEOUT			1000

#define PACKET_HEADER_LEN	4
#define DATA_HEADER_LEN		4

#define PROTOCOL_ERROR		(-EPROTO)
#define BUFFER_TOO_SMALL	(-ENOSPC)

#if 0
#define DEBUG(...) fprintf(stderr, __VA_ARGS__)
#else
#define DEBUG(...)
#endif

//#define DUMP_BUFFERS

#ifdef DUMP_BUFFERS
void dump_buffer(size_t len, const void *buffer)
{
        size_t i;

        printf("%02zx: ", len);
        for(i = 0; i < len; i++)
                printf("%02x ", ((unsigned char *) buffer)[i]);
        printf("\n");
}
#endif

static libusb_context *ni_ctx = NULL;

/*
 * niusb6501_init
 *
 * DESCRIPTION:
 * Initializes the library. Must be called before any other function.
 *
 * RETURNS:
 * 0 on success
 * <0 on error
 */

int niusb6501_init(void)
{
	if(ni_ctx)
		return 0;
	return libusb_init(&ni_ctx);
}

/*
 * niusb6501_exit
 *
 * DESCRIPTION:
 * Releases resources held by the library.
 */

void niusb6501_exit(void)
{
	if(ni_ctx)
	{
		libusb_exit(ni_ctx);
		ni_ctx = NULL;
	}
}

/*
 * niusb6501_strerror
 *
 * DESCRIPTION:
 * Returns a human-readable description for an error returned by any
 * niusb6501_* function. Handles both library-defined errors and libusb
 * errors.
 */

const char *niusb6501_strerror(int err)
{
	switch(err)
	{
		case 0:                return "Success";
		case PROTOCOL_ERROR:   return "Protocol error";
		case BUFFER_TOO_SMALL: return "Buffer too small";
		case -EINVAL:          return "Invalid argument";
		default:               return libusb_strerror(err);
	}
}

int niusb6501_is_success(size_t len, const void *buffer)
{
//	static const char success_packet[8] = "\x00\x08\x01\x00\x00\x00\x00\x02";
	static const char success_packet[8] = {0x00,0x08,0x01,0x00,0x00,0x00,0x00,0x02};

	if(len != sizeof success_packet)
		return 0;
	return !memcmp(buffer, success_packet, sizeof success_packet);
}

int niusb6501_packet_matches(size_t len, const void *buffer, size_t expect_len, const void *expect, const void *mask)
{
	size_t i;
	unsigned char b, e, m;
	if(len != expect_len)
		return 0;
	for(i = 0; i < len; i++)
	{
		b = ((unsigned char *) buffer)[i];
		e = ((unsigned char *) expect)[i];
		m = ((unsigned char *) mask)[i];

		if((b & m) != (e & m))
			return 0;
	}
	return 1;
}

int niusb6501_send_request(niusb6501_handle *handle, unsigned char cmd, size_t request_len, const void *request, size_t *result_len, void *result)
{
	libusb_device_handle *usb_handle = (libusb_device_handle *) handle;
	unsigned char buffer[256];
	int transferred;
	int status;

	if(request_len > 255-(PACKET_HEADER_LEN+DATA_HEADER_LEN))
	{
		DEBUG("request too long (%zu > %d bytes)\n", request_len, 255-(PACKET_HEADER_LEN+DATA_HEADER_LEN));
		return -EINVAL;
	}

	buffer[0] = 0x00;
	buffer[1] = 0x01;
	buffer[2] = 0x00;
	buffer[3] = request_len+PACKET_HEADER_LEN+DATA_HEADER_LEN;
	buffer[4] = 0x00;
	buffer[5] = request_len+DATA_HEADER_LEN;
	buffer[6] = 0x01;
	buffer[7] = cmd;

	memcpy(&buffer[PACKET_HEADER_LEN+DATA_HEADER_LEN], request, request_len);
#ifdef DUMP_BUFFERS
	dump_buffer(request_len+PACKET_HEADER_LEN+DATA_HEADER_LEN, buffer);
#endif

	/* send command */
	DEBUG("send command\n");
	status = libusb_bulk_transfer(
		usb_handle,
		EP_OUT,
		buffer,
		request_len+PACKET_HEADER_LEN+DATA_HEADER_LEN,
		&transferred,
		TIMEOUT
	);
	if(status != 0)
		return status;

	/* read result */
	DEBUG("read result\n");
	status = libusb_bulk_transfer(
		usb_handle,
		EP_IN,
		buffer,
		sizeof buffer,
		&transferred,
		TIMEOUT
	);
	if(status != 0)
		return status;
#ifdef DUMP_BUFFERS
	dump_buffer(transferred, buffer);
#endif
	if(transferred < PACKET_HEADER_LEN)
		return PROTOCOL_ERROR;
	if((size_t)(transferred-PACKET_HEADER_LEN) > *result_len)
		return BUFFER_TOO_SMALL;
	*result_len = transferred-PACKET_HEADER_LEN;
	memcpy(result, &buffer[PACKET_HEADER_LEN], transferred-PACKET_HEADER_LEN);

	return 0;
}

/*
 * niusb6501_list_devices
 *
 * DESCRIPTION:
 * Lists all NI USB-6501 devices found on the system. Devices returned
 * here must be released by passing them back to
 * niusb6501_free_device_list.
 *
 * PARAMS:
 * devices	pointer to array of niusb6501_device *, where the list
 *		of devices will be stored
 * size		maximum number of entries in devices
 *
 * RETURNS:
 * number of devices that have been detected
 */

size_t niusb6501_list_devices(niusb6501_device *devices[], size_t size)
{
	libusb_device **list;
	ssize_t n, i;
	size_t count = 0;

	if(!ni_ctx)
		return 0;

	n = libusb_get_device_list(ni_ctx, &list);
	if(n < 0)
		return 0;

	for(i = 0; i < n; i++)
	{
		struct libusb_device_descriptor desc;
		if(libusb_get_device_descriptor(list[i], &desc) != 0)
			continue;
		if(desc.idVendor == VENDOR_ID && desc.idProduct == PRODUCT_ID)
		{
			if(count < size)
			{
				libusb_ref_device(list[i]);
				devices[count++] = (niusb6501_device *) list[i];
			}
		}
	}

	/* unrefs every device in `list`; ones we kept were ref'd above */
	libusb_free_device_list(list, 1);
	return count;
}

/*
 * niusb6501_free_device_list
 *
 * DESCRIPTION:
 * Releases the references held on devices returned by
 * niusb6501_list_devices.
 */

void niusb6501_free_device_list(niusb6501_device *devices[], size_t count)
{
	size_t i;
	for(i = 0; i < count; i++)
	{
		if(devices[i])
		{
			libusb_unref_device((libusb_device *) devices[i]);
			devices[i] = NULL;
		}
	}
}

/*
 * niusb6501_open_device
 *
 * DESCRIPTION:
 * Opens an NI USB-6501 device.
 *
 * PARAMS:
 * device	pointer to a niusb6501_device
 *
 * RETURNS:
 * handle for the device on success
 * NULL on error
 */

niusb6501_handle *niusb6501_open_device(niusb6501_device *device)
{
	libusb_device_handle *handle;
	int status;

	status = libusb_open((libusb_device *) device, &handle);
	if(status != 0)
		return NULL;

	/* On Linux a generic kernel driver may have grabbed the device.
	   On macOS/Windows this is a no-op or returns NOT_SUPPORTED. */
	libusb_set_auto_detach_kernel_driver(handle, 1);

	status = libusb_claim_interface(handle, INTERFACE_NUMBER);
	if(status != 0)
	{
		libusb_close(handle);
		return NULL;
	}

	return (niusb6501_handle *) handle;
}

/*
 * niusb6501_close_device
 *
 * DESCRIPTION:
 * Closes an NI USB-6501 device that has been opened with niusb6501_open_device.
 *
 * PARAMS:
 * handle	handle of the device
 *
 * RETURNS:
 * 0 on success
 * <0 on error
 */

int niusb6501_close_device(niusb6501_handle *handle)
{
	libusb_device_handle *h = (libusb_device_handle *) handle;
	libusb_release_interface(h, INTERFACE_NUMBER);
	libusb_close(h);
	return 0;
}

/*
 * niusb6501_start_counter
 *
 * DESCRIPTION:
 * Starts the counter.
 *
 * RETURNS:
 * 0 on success
 * <0 on error
 */

int niusb6501_start_counter(niusb6501_handle *handle)
{
	unsigned char result[8];
	size_t result_len = sizeof result;
//	static const unsigned char request[4] = "\x02\x20\x00\x00";
	static const unsigned char request[4] = {0x02,0x20,0x00,0x00};
	int status;

	status = niusb6501_send_request(handle, 0x09, sizeof request, request, &result_len, result);
	if(status < 0)
		return status;
	if(!niusb6501_is_success(result_len, result))
		return PROTOCOL_ERROR;
	return 0;
}

/*
 * niusb6501_stop_counter
 *
 * DESCRIPTION:
 * Stops the counter.
 *
 * RETURNS:
 * 0 on success
 * <0 on error
 */

int niusb6501_stop_counter(niusb6501_handle *handle)
{
	unsigned char result[8];
	size_t result_len = sizeof result;
//	static const unsigned char request[4] = "\x02\x20\x00\x00";
	static const unsigned char request[4] = {0x02,0x20,0x00,0x00};
	int status;

	status = niusb6501_send_request(handle, 0x0c, sizeof request, request, &result_len, result);
	if(status < 0)
		return status;
	if(!niusb6501_is_success(result_len, result))
		return PROTOCOL_ERROR;
	return 0;
}

/*
 * niusb6501_read_port
 *
 * DESCRIPTION:
 * Reads a port.
 *
 * PARAMS:
 * port		number of the port
 * value	pointer to a variable to receive the value
 *
 * RETURNS:
 * 0 on success
 * <0 on error
 */

int niusb6501_read_port(niusb6501_handle *handle, unsigned char port, unsigned char *value)
{
	unsigned char result[12];
	size_t result_len = sizeof result;
//	unsigned char request[8] = "\x02\x10\x00\x00\x00\x03\x00\x00";
	unsigned char request[8] = {0x02,0x10,0x00,0x00,0x00,0x03,0x00,0x00};
	int status;

	request[6] = port;

	status = niusb6501_send_request(handle, 0x0e, sizeof request, request, &result_len, result);
	if(status < 0)
		return status;
	if(!niusb6501_packet_matches(result_len, result, 12, "\x00\x0c\x01\x00\x00\x00\x00\x02\x00\x03\x00\x00", "\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\x00\xff"))
		return PROTOCOL_ERROR;

	*value = result[10];

	return 0;
}

/*
 * niusb6501_read_counter
 *
 * DESCRIPTION:
 * Reads the counter.
 *
 * PARAMS:
 * value	pointer to a variable to receive the value
 *
 * RETURNS:
 * 0 on success
 * <0 on error
 */

int niusb6501_read_counter(niusb6501_handle *handle, unsigned long *value)
{
	unsigned char result[12];
	size_t result_len = sizeof result;
//	unsigned char request[4] = "\x02\x20\x00\x00";
	unsigned char request[4] = {0x02,0x20,0x00,0x00};
	int status;

	status = niusb6501_send_request(handle, 0x0e, sizeof request, request, &result_len, result);
	if(status < 0)
		return status;

	if(!niusb6501_packet_matches(result_len, result, 12, "\x00\x0c\x01\x00\x00\x00\x00\x02\x00\x00\x00\x00", "\xff\xff\xff\xff\xff\xff\xff\xff\x00\x00\x00\x00"))
		return PROTOCOL_ERROR;

	*value = (result[8] << 24) | (result[9] << 16) | (result[10] << 8) | result[11];

	return 0;
}

/*
 * niusb6501_write_port
 *
 * DESCRIPTION:
 * Writes a port.
 *
 * PARAMS:
 * port		number of the port
 * value	value to write to the port
 *
 * RETURNS:
 * 0 on success
 * <0 on error
 */

int niusb6501_write_port(niusb6501_handle *handle, unsigned char port, unsigned char value)
{
	unsigned char result[8];
	size_t result_len = sizeof result;
//	unsigned char request[12] = "\x02\x10\x00\x00\x00\x03\x00\x00\x03\x00\x00\x00";
	unsigned char request[12] = {0x02,0x10,0x00,0x00,0x00,0x03,0x00,0x00,0x03,0x00,0x00,0x00};
	int status;

	request[6] = port;
	request[9] = value;

	status = niusb6501_send_request(handle, 0x0f, sizeof request, request, &result_len, result);
	if(status < 0)
		return status;
	if(!niusb6501_is_success(result_len, result))
		return PROTOCOL_ERROR;
	return 0;
}

/*
 * niusb6501_write_counter
 *
 * DESCRIPTION:
 * Writes the counter.
 *
 * PARAMS:
 * value	value to write to the counter
 *
 * RETURNS:
 * 0 on success
 * <0 on error
 */

int niusb6501_write_counter(niusb6501_handle *handle, unsigned long value)
{
	unsigned char result[8];
	size_t result_len = sizeof result;
//	unsigned char request[8] = "\x02\x20\x00\x00\x00\x00\x00\x00";
	unsigned char request[8] = {0x02,0x20,0x00,0x00,0x00,0x00,0x00,0x00};
	int status;

	request[4] = (value >> 24) & 0xff;
	request[5] = (value >> 16) & 0xff;
	request[6] = (value >> 8)  & 0xff;
	request[7] = value         & 0xff;

	status = niusb6501_send_request(handle, 0x0f, sizeof request, request, &result_len, result);
	if(status < 0)
		return status;
	if(!niusb6501_is_success(result_len, result))
		return PROTOCOL_ERROR;
	return 0;
}

/*
 * niusb6501_set_io_mode
 *
 * DESCRIPTION:
 * Sets the I/O mode for the ports.
 *
 * PARAMS:
 * port0-port2	bit masks for the ports
 *		0 = input
 *		1 = output
 *
 * RETURNS:
 * 0 on success
 * <0 on error
 */

int niusb6501_set_io_mode(niusb6501_handle *handle, unsigned char port0, unsigned char port1, unsigned char port2)
{
	unsigned char result[8];
	size_t result_len = sizeof result;
//	unsigned char request[16] = "\x02\x10\x00\x00\x00\x05\x00\x00\x00\x00\x05\x00\x00\x00\x00\x00";
	unsigned char request[16] = {0x02,0x10,0x00,0x00,0x00,0x05,0x00,0x00,0x00,0x00,0x05,0x00,0x00,0x00,0x00,0x00};
	int status;

	request[6] = port0;
	request[7] = port1;
	request[8] = port2;

	status = niusb6501_send_request(handle, 0x12, sizeof request, request, &result_len, result);
	if(status < 0)
		return status;
	if(!niusb6501_is_success(result_len, result))
		return PROTOCOL_ERROR;
	return 0;
}
