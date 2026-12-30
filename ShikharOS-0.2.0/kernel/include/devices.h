#pragma once
#include "os.h"
#define DISK_SECTORS 2048u
#define SECTOR 512u
void devices_init(uint64_t phys, uint64_t virt);
bool block_available(void);
bool block_read(unsigned sector, void *buf, unsigned count);
bool block_write(unsigned sector, const void *buf, unsigned count);
bool block_flush(void);
const uint8_t *ethernet_mac(void);
bool ethernet_send(const uint8_t *buf, unsigned size);
int ethernet_receive(uint8_t *buf, unsigned cap);
void home_mount(void);
const char *home_status(void);
bool home_online(void);
uint64_t home_generation(void);
const char *home_sync(void);
void net_command(const char *arg);
void net_probe(void);
const char *net_status(void);
void desktop(void);
