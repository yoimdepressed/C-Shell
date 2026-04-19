// sham.h
#ifndef sham_h
#define sham_h

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/time.h>
#include <stdint.h>
#include <stdarg.h>
#include <time.h>
#include <openssl/md5.h>

#define SYN 0x1
#define ACK 0x2
#define FIN 0x4
#define DATA 0x8 // Good practice to have a DATA flag

// NEW: Define the size of the header part of the shazam struct
#define HEADER_SIZE (sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint16_t) + sizeof(uint16_t))

typedef struct sham_header {
    uint32_t seq_num;
    uint32_t ack_num;
    uint16_t flags;
    uint16_t window_size;
    char data[1024];
} shazam;

typedef struct {
    shazam pkt;
    struct timeval sent_time;
    int acked;
} window_slot;

#endif