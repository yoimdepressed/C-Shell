#include "sham.h"

#define WINDOW_SIZE 4
#define PACKET_SIZE 1024
#define RTO_MS 500

int mode = 0; // 0=file transfer, 1=chat
FILE *log_file = NULL;
int logging_enabled = 0;  // Added logging_enabled flag
struct sockaddr_in server_addr;
socklen_t addrlen = sizeof(struct sockaddr_in);

// init log system
void init_log(const char *role)
{
    char *env = getenv("RUDP_LOG");
    if(env && strcmp(env, "1") == 0)
    {
        logging_enabled = 1;  // Set the flag
        if(strcmp(role, "client") == 0)
            log_file = fopen("client_log.txt", "w");
        if(!log_file) {
            logging_enabled = 0;  // Disable if file open fails
        }
    }
}

// log_event function - FIXED to write to log file
void log_event(const char *fmt, ...)
{
    if(!logging_enabled || !log_file) return;  // Check both conditions
    
    char time_buffer[30];
    struct timeval tv;
    time_t curtime;
    gettimeofday(&tv, NULL);
    curtime = tv.tv_sec;
    strftime(time_buffer, 30, "%Y-%m-%d %H:%M:%S", localtime(&curtime));
    
    fprintf(log_file, "[%s.%06ld] [LOG] ", time_buffer, tv.tv_usec);  // Write to log_file
    va_list args;
    va_start(args, fmt);
    vfprintf(log_file, fmt, args);  // Write to log_file
    va_end(args);
    fprintf(log_file, "\n");  // Write to log_file
    fflush(log_file);  // Flush log_file
}

// 3 way handshake
void establish_connection(int sock, struct sockaddr_in *servaddr, socklen_t len)
{
    memcpy(&server_addr, servaddr, len);
    int x = 100;
    shazam p1;
    p1.seq_num = x;
    p1.ack_num = 0;
    p1.flags = SYN;
    p1.window_size = 0;

    sendto(sock, &p1, sizeof(p1), 0, (struct sockaddr*)servaddr, len);
    log_event("SND SYN SEQ=%d", p1.seq_num);

    recvfrom(sock, &p1, sizeof(p1), 0, (struct sockaddr*)&server_addr, &addrlen);
    
    if((p1.flags & SYN) && (p1.flags & ACK))
    {
        log_event("RCV SYN SEQ=%d", p1.seq_num);  // Log received SYN
        log_event("RCV SYN-ACK SEQ=%d ACK=%d", p1.seq_num, p1.ack_num);  // Added proper SYN-ACK log
        
        shazam p2;
        p2.seq_num = x+1;
        p2.ack_num = p1.seq_num + 1;
        p2.flags = ACK;
        p2.window_size = 0;

        sendto(sock, &p2, sizeof(p2), 0, (struct sockaddr*)&server_addr, addrlen);
        log_event("SND ACK FOR SYN");
    }
}

// 4 way handshake (Active close by client)
void terminate_connection(int sock, int *state)
{
    shazam p3;
    p3.seq_num = 0;
    p3.ack_num = 0;
    p3.flags = FIN;
    p3.window_size = 0;
    sendto(sock, &p3, sizeof(p3), 0, (struct sockaddr*)&server_addr, addrlen);
    log_event("SND FIN SEQ=%d", p3.seq_num);

    shazam p4;
    // Wait for ACK for our FIN
    recvfrom(sock, &p4, sizeof(p4), 0, (struct sockaddr*)&server_addr, &addrlen);
    if(p4.flags & ACK)
    {
        log_event("RCV ACK FOR FIN");
    }
    
    // Wait for server's FIN
    recvfrom(sock, &p4, sizeof(p4), 0, (struct sockaddr*)&server_addr, &addrlen);
    if(p4.flags & FIN)
    {
        log_event("RCV FIN SEQ=%d", p4.seq_num);
        
        shazam p5;
        p5.seq_num = 0;
        p5.ack_num = p4.seq_num + 1;
        p5.flags = ACK;
        p5.window_size = 0;
        sendto(sock, &p5, sizeof(p5), 0, (struct sockaddr*)&server_addr, addrlen);
        log_event("SND ACK FOR FIN");
        *state = 0;
    }
}

// File transfer
void send_file(int sock, const char *filename)
{
    FILE *fp = fopen(filename, "rb");
    if(!fp) { printf("File not found\n"); return; }

    int base = 1;
    int nextseq = 1;
    window_slot window[WINDOW_SIZE];
    int window_count = 0;
    char buffer[PACKET_SIZE];
    int n;
    int file_done = 0;

    while(1)
    {
        // Fill window
        while(window_count < WINDOW_SIZE && !file_done)
        {
            n = fread(buffer, 1, PACKET_SIZE, fp);
            if(n > 0) {
                shazam pkt;
                pkt.seq_num = nextseq;
                pkt.ack_num = 0;
                pkt.flags = DATA;
                pkt.window_size = n; // Store actual data length
                memcpy(pkt.data, buffer, n);

                sendto(sock, &pkt, sizeof(pkt), 0, (struct sockaddr*)&server_addr, addrlen);
                log_event("SND DATA SEQ=%d LEN=%d", pkt.seq_num, n);

                window[window_count].pkt = pkt;
                gettimeofday(&window[window_count].sent_time, NULL);
                window[window_count].acked = 0;
                window_count++;
                nextseq += n;
            } else {
                file_done = 1;
            }
        }

        if(window_count == 0 && file_done) break;  // All done

        // Check for ACKs with timeout
        fd_set read_fds;
        struct timeval timeout;
        timeout.tv_sec = 0;
        timeout.tv_usec = 100000;  // 100ms for checking
        
        FD_ZERO(&read_fds);
        FD_SET(sock, &read_fds);
        
        if(select(sock+1, &read_fds, NULL, NULL, &timeout) > 0)
        {
            shazam ack_pkt;
            struct sockaddr_in from;
            socklen_t fromlen = sizeof(from);
            
            int received = recvfrom(sock, &ack_pkt, sizeof(ack_pkt), 0, 
                                  (struct sockaddr*)&from, &fromlen);
            
            if(received > 0 && (ack_pkt.flags & ACK))
            {
                log_event("RCV ACK=%d", ack_pkt.ack_num);
                
                // Mark all packets up to ack_num as acknowledged
                for(int i=0; i<window_count; i++)
                {
                    if(window[i].pkt.seq_num < ack_pkt.ack_num)
                    {
                        window[i].acked = 1;
                    }
                }

                // Remove acknowledged packets from window
                int shift = 0;
                for(int i=0; i<window_count; i++)
                {
                    if(window[i].acked) shift++;
                    else break;
                }
                
                if(shift > 0) {
                    for(int i=0; i<window_count-shift; i++)
                        window[i] = window[i+shift];
                    window_count -= shift;
                    base = ack_pkt.ack_num;
                }
            }
        }

        // Check for timeouts and retransmit
        struct timeval now;
        gettimeofday(&now, NULL);
        for(int i=0; i<window_count; i++)
        {
            if(!window[i].acked)
            {
                long elapsed_ms = (now.tv_sec - window[i].sent_time.tv_sec)*1000 + 
                                 (now.tv_usec - window[i].sent_time.tv_usec)/1000;
                if(elapsed_ms > RTO_MS)
                {
                    log_event("TIMEOUT SEQ=%d", window[i].pkt.seq_num);
                    sendto(sock, &window[i].pkt, sizeof(window[i].pkt), 0, 
                          (struct sockaddr*)&server_addr, addrlen);
                    log_event("RETX DATA SEQ=%d LEN=%d", window[i].pkt.seq_num, 
                             window[i].pkt.window_size);
                    gettimeofday(&window[i].sent_time, NULL);
                }
            }
        }
    }

    fclose(fp);
}

// Chat mode
// #here: Changed function to return an int. It returns 0 if connection is already closed, 1 otherwise.
int chat_mode(int sock)
{
    int state = 1;
    fd_set read_fds;
    char msg[1024];

    while(state)
    {
        FD_ZERO(&read_fds);
        FD_SET(0, &read_fds);
        FD_SET(sock, &read_fds);
        
        struct timeval timeout;
        timeout.tv_sec = 0;
        timeout.tv_usec = 100000;  // 100ms timeout
        
        int ready = select(sock+1, &read_fds, NULL, NULL, &timeout);

        if(ready > 0 && FD_ISSET(0, &read_fds))
        {
            if(fgets(msg, sizeof(msg), stdin) != NULL) {
                if(strcmp(msg, "/quit\n") == 0)
                {
                    // #here: Don't terminate here. Just break the loop and let main handle it.
                    state = 0;
                    break;
                }
                shazam pkt;
                pkt.seq_num = 0;
                pkt.ack_num = 0;
                pkt.flags = DATA;
                pkt.window_size = strlen(msg);
                strcpy(pkt.data, msg);
                sendto(sock, &pkt, sizeof(pkt), 0, (struct sockaddr*)&server_addr, addrlen);
            }
        }

        if(ready > 0 && FD_ISSET(sock, &read_fds))
        {
            shazam pkt;
            struct sockaddr_in from;
            socklen_t fromlen = sizeof(from);
            recvfrom(sock, &pkt, sizeof(pkt), 0, (struct sockaddr*)&from, &fromlen);
            
            // #here: Add logic to handle server-initiated FIN (passive close)
            if(pkt.flags & FIN) {
                log_event("RCV FIN from server SEQ=%d", pkt.seq_num);
                
                // 1. Send ACK for server's FIN
                shazam ack_fin;
                ack_fin.seq_num = 0;
                ack_fin.ack_num = pkt.seq_num + 1;
                ack_fin.flags = ACK;
                ack_fin.window_size = 0;
                sendto(sock, &ack_fin, sizeof(ack_fin), 0, (struct sockaddr*)&server_addr, addrlen);
                log_event("SND ACK FOR SERVER'S FIN");
                
                // 2. Send our own FIN
                shazam fin_pkt;
                fin_pkt.seq_num = 0;
                fin_pkt.ack_num = 0;
                fin_pkt.flags = FIN;
                fin_pkt.window_size = 0;
                sendto(sock, &fin_pkt, sizeof(fin_pkt), 0, (struct sockaddr*)&server_addr, addrlen);
                log_event("SND FIN TO SERVER");
                
                // 3. Wait for final ACK from server
                shazam final_ack;
                recvfrom(sock, &final_ack, sizeof(final_ack), 0, NULL, NULL);
                if (final_ack.flags & ACK) {
                    log_event("RCV FINAL ACK FROM SERVER");
                }
                
                return 0; // Connection is now closed. Return 0.
            }
            // #here: Use else-if to only print data from DATA packets
            else if (pkt.flags & DATA) {
                printf("Server: %s", pkt.data);
            }
        }
    }
    return 1; // Connection still needs to be closed by main.
}

int main(int argc, char *argv[])
{
    if(argc < 4) { 
        printf("Usage: ./client <ip> <port> <file> <output> [--chat] [loss_rate]\n"); 
        printf("   or: ./client <ip> <port> --chat [loss_rate]\n");
        return 1; 
    }

    char *server_ip = argv[1];
    int port = atoi(argv[2]);
    char *input_file = NULL;
    char *output_file = NULL;
    
    // Check if chat mode
    if(strcmp(argv[3], "--chat") == 0) {
        mode = 1;
    } else {
        // File transfer mode
        mode = 0;
        input_file = argv[3];
        if(argc > 4) {
            if(strcmp(argv[4], "--chat") != 0) {
                output_file = argv[4];
            }
        }
    }

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if(sock < 0) { perror("socket"); return 1; }

    struct sockaddr_in server;
    server.sin_family = AF_INET;
    server.sin_port = htons(port);
    server.sin_addr.s_addr = inet_addr(server_ip);

    init_log("client");

    establish_connection(sock, &server, sizeof(server));

    int connection_is_open = 1;

    if(mode == 0 && input_file != NULL)
        send_file(sock, input_file);
    else if(mode == 1)
        // #here: Capture the return value from chat_mode
        connection_is_open = chat_mode(sock);

    // #here: Only call terminate_connection if chat_mode didn't already close it
    if (connection_is_open) {
        int state = 1;
        terminate_connection(sock, &state);
    }

    if(log_file) fclose(log_file);

    close(sock);
    return 0;
}