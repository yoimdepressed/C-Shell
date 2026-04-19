#include "sham.h"

#define PACKET_SIZE 1024
#define MAX_WINDOW 10

int logging_enabled = 0;
FILE *log_file = NULL;
struct sockaddr_in client_addr;
socklen_t addrlen = sizeof(struct sockaddr_in);
float loss_rate = 0.0;  // Added for packet loss simulation

void log_event(const char *fmt, ...)
{
    if(!logging_enabled || !log_file) return;  // Check log_file is not NULL
    char tbuf[30];
    struct timeval tv;
    time_t cur;
    gettimeofday(&tv, NULL);
    cur = tv.tv_sec;
    strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", localtime(&cur));
    va_list args;
    va_start(args, fmt);
    fprintf(log_file, "[%s.%06ld] [LOG] ", tbuf, tv.tv_usec);
    vfprintf(log_file, fmt, args);
    fprintf(log_file, "\n");
    fflush(log_file);
    va_end(args);
}

// Function to simulate packet loss
int should_drop_packet()
{
    if(loss_rate == 0.0) return 0;
    return ((float)rand() / RAND_MAX) < loss_rate;
}

void establish_connection(int sock)
{
    int x = 1000;
    shazam p1;
    
    // Receive SYN from client and store client address
    recvfrom(sock, &p1, sizeof(p1), 0, (struct sockaddr*)&client_addr, &addrlen);
    if(p1.flags & SYN)
    {
        log_event("RCV SYN SEQ=%d", p1.seq_num);

        shazam p2;
        p2.seq_num = x;
        p2.ack_num = p1.seq_num + 1;
        p2.flags = SYN | ACK;
        p2.window_size = MAX_WINDOW*PACKET_SIZE;

        // Send SYN-ACK to client
        sendto(sock, &p2, sizeof(p2), 0, (struct sockaddr*)&client_addr, addrlen);
        log_event("SND SYN-ACK SEQ=%d ACK=%d", p2.seq_num, p2.ack_num);

        // Receive ACK from client
        recvfrom(sock, &p1, sizeof(p1), 0, (struct sockaddr*)&client_addr, &addrlen);
        if(p1.flags & ACK)
        {
            log_event("RCV ACK FOR SYN");
        }
    }
}

void receive_file(int sock, const char *filename)
{
    FILE *fp = fopen(filename, "wb");
    if(!fp) { printf("Cannot create file\n"); return; }

    int expected_seq = 1;  // Start from 1 as client starts sending from seq 1
    int available_window = MAX_WINDOW * PACKET_SIZE;
    shazam buffer[MAX_WINDOW];
    int buffered = 0;

    while(1)
    {
        shazam pkt;
        // Receive from client
        int received = recvfrom(sock, &pkt, sizeof(pkt), 0, (struct sockaddr*)&client_addr, &addrlen);
        
        if(received <= 0) continue;
        
        if(pkt.flags & FIN) {
            log_event("RCV FIN SEQ=%d", pkt.seq_num);
            
            // Send ACK for FIN
            shazam ack_fin;
            ack_fin.seq_num = 0;
            ack_fin.ack_num = pkt.seq_num + 1;
            ack_fin.flags = ACK;
            ack_fin.window_size = available_window;
            sendto(sock, &ack_fin, sizeof(ack_fin), 0, (struct sockaddr*)&client_addr, addrlen);
            log_event("SND ACK FOR FIN");
            
            // Send our FIN
            shazam fin_pkt;
            fin_pkt.seq_num = 0;
            fin_pkt.ack_num = 0;
            fin_pkt.flags = FIN;
            fin_pkt.window_size = 0;
            sendto(sock, &fin_pkt, sizeof(fin_pkt), 0, (struct sockaddr*)&client_addr, addrlen);
            log_event("SND FIN SEQ=%d", fin_pkt.seq_num);
            
            // Wait for final ACK
            shazam final_ack;
            recvfrom(sock, &final_ack, sizeof(final_ack), 0, (struct sockaddr*)&client_addr, &addrlen);
            if(final_ack.flags & ACK) {
                log_event("RCV ACK=%d", final_ack.ack_num);
            }
            break;
        }

        // Check if this is a DATA packet
        if(pkt.flags & DATA) {
            // Simulate packet loss for data packets
            if(should_drop_packet()) {
                log_event("DROP DATA SEQ=%d", pkt.seq_num);
                continue;  // Drop the packet
            }
            
            // Use actual data length from window_size field
            int data_len = pkt.window_size;
            log_event("RCV DATA SEQ=%d LEN=%d", pkt.seq_num, data_len);

            if(pkt.seq_num == expected_seq)
            {
                fwrite(pkt.data, 1, data_len, fp);
                expected_seq += data_len;
                available_window = MAX_WINDOW * PACKET_SIZE;  // Reset window

                // Check buffered packets
                int processed = 1;
                while(processed) {
                    processed = 0;
                    for(int i=0; i<buffered; i++)
                    {
                        if(buffer[i].seq_num == expected_seq)
                        {
                            int buffered_len = buffer[i].window_size;
                            fwrite(buffer[i].data, 1, buffered_len, fp);
                            expected_seq += buffered_len;

                            // Remove from buffer
                            for(int j=i; j<buffered-1; j++)
                                buffer[j] = buffer[j+1];
                            buffered--;
                            processed = 1;
                            break;
                        }
                    }
                }
            }
            else if(pkt.seq_num > expected_seq && buffered < MAX_WINDOW)
            {
                // Buffer out-of-order packet
                buffer[buffered++] = pkt;
            }

            // Send cumulative ACK
            shazam ack_pkt;
            ack_pkt.seq_num = 0;
            ack_pkt.ack_num = expected_seq;
            ack_pkt.flags = ACK;
            ack_pkt.window_size = available_window;

            // Send ACK to client
            sendto(sock, &ack_pkt, sizeof(ack_pkt), 0, (struct sockaddr*)&client_addr, addrlen);
            log_event("SND ACK=%d WIN=%d", ack_pkt.ack_num, ack_pkt.window_size);
        }
    }

    fclose(fp);

    // Calculate MD5
    unsigned char c[MD5_DIGEST_LENGTH];
    int i;
    FILE *inFile = fopen(filename, "rb");
    if(!inFile) { perror("fopen"); return; }

    MD5_CTX mdContext;
    MD5_Init(&mdContext);
    unsigned char data[1024];
    int bytes;
    while((bytes = fread(data, 1, 1024, inFile)) != 0)
        MD5_Update(&mdContext, data, bytes);
    MD5_Final(c, &mdContext);
    fclose(inFile);

    printf("MD5: ");
    for(i = 0; i < MD5_DIGEST_LENGTH; i++)
        printf("%02x", c[i]);
    printf("\n");
}


// #here: Added function for server to actively terminate the connection
void terminate_connection_active(int sock)
{
    shazam p3;
    p3.seq_num = 999; // Sequence number for FIN, can be arbitrary for this app
    p3.ack_num = 0;
    p3.flags = FIN;
    p3.window_size = 0;
    sendto(sock, &p3, sizeof(p3), 0, (struct sockaddr*)&client_addr, addrlen);
    log_event("SND FIN SEQ=%d", p3.seq_num);

    shazam p4;
    // Wait for ACK for our FIN
    recvfrom(sock, &p4, sizeof(p4), 0, (struct sockaddr*)&client_addr, &addrlen);
    if(p4.flags & ACK)
    {
        log_event("RCV ACK FOR FIN");
    }
    
    // Wait for client's FIN
    recvfrom(sock, &p4, sizeof(p4), 0, (struct sockaddr*)&client_addr, &addrlen);
    if(p4.flags & FIN)
    {
        log_event("RCV FIN SEQ=%d", p4.seq_num);
        
        shazam p5;
        p5.seq_num = 0;
        p5.ack_num = p4.seq_num + 1;
        p5.flags = ACK;
        p5.window_size = 0;
        sendto(sock, &p5, sizeof(p5), 0, (struct sockaddr*)&client_addr, addrlen);
        log_event("SND ACK FOR FIN");
    }
}


void chat_mode(int sock)
{
    fd_set readfds;
    char buf[PACKET_SIZE];
    int running = 1;

    while(running)
    {
        FD_ZERO(&readfds);
        FD_SET(0, &readfds); // stdin
        FD_SET(sock, &readfds);
        int maxfd = sock;

        select(maxfd+1, &readfds, NULL, NULL, NULL);

        // If user typed something
        if(FD_ISSET(0, &readfds))
        {
            fgets(buf, sizeof(buf), stdin);
            if(strncmp(buf, "/quit", 5) == 0)
            {
                // #here: Call the active termination function before breaking the loop
                terminate_connection_active(sock);
                running = 0;
                break;
            }
            shazam pkt;
            pkt.seq_num = 0;
            pkt.ack_num = 0;
            pkt.flags = DATA;
            pkt.window_size = strlen(buf);
            strncpy(pkt.data, buf, PACKET_SIZE);
            // Send to client
            sendto(sock, &pkt, sizeof(pkt), 0, (struct sockaddr*)&client_addr, addrlen);
        }

        // If packet received from client
        if(FD_ISSET(sock, &readfds))
        {
            shazam pkt;
            // Receive from client
            recvfrom(sock, &pkt, sizeof(pkt), 0, (struct sockaddr*)&client_addr, &addrlen);
            if(pkt.flags & FIN) {
                // Handle FIN in chat mode (This is the passive close)
                log_event("RCV FIN SEQ=%d", pkt.seq_num);
                
                shazam ack_fin;
                ack_fin.seq_num = 0;
                ack_fin.ack_num = pkt.seq_num + 1;
                ack_fin.flags = ACK;
                ack_fin.window_size = 0;
                sendto(sock, &ack_fin, sizeof(ack_fin), 0, (struct sockaddr*)&client_addr, addrlen);
                log_event("SND ACK FOR FIN");
                
                shazam fin_pkt;
                fin_pkt.seq_num = 0;
                fin_pkt.ack_num = 0;
                fin_pkt.flags = FIN;
                fin_pkt.window_size = 0;
                sendto(sock, &fin_pkt, sizeof(fin_pkt), 0, (struct sockaddr*)&client_addr, addrlen);
                log_event("SND FIN SEQ=%d", fin_pkt.seq_num);
                
                shazam final_ack;
                recvfrom(sock, &final_ack, sizeof(final_ack), 0, (struct sockaddr*)&client_addr, &addrlen);
                if(final_ack.flags & ACK) {
                    log_event("RCV ACK=%d", final_ack.ack_num);
                }
                running = 0;
                break;
            }
            // #here: Check for DATA flag before printing to avoid printing garbage from FIN packets
            else if (pkt.flags & DATA) {
                printf("Client: %s", pkt.data);
            }
        }
    }
}

int main(int argc, char *argv[])
{
    if(argc < 2) { printf("Usage: ./server <port> [--chat] [loss_rate]\n"); return 1; }

    int port = atoi(argv[1]);
    int chat = 0;
    
    // Parse arguments
    for(int i = 2; i < argc; i++) {
        if(strcmp(argv[i], "--chat") == 0) {
            chat = 1;
        } else {
            // Try to parse as loss rate
            float rate = atof(argv[i]);
            if(rate >= 0.0 && rate <= 1.0) {
                loss_rate = rate;
            }
        }
    }

    // Enable logging based on environment variable
    char *env = getenv("RUDP_LOG");
    if(env && strcmp(env, "1") == 0)
    {
        logging_enabled = 1;
        log_file = fopen("server_log.txt", "w");
        if(!log_file) {
            perror("Failed to open log file");
            logging_enabled = 0;
        }
    }

    // Seed random number generator for packet loss simulation
    srand(time(NULL));

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if(sock < 0) { perror("socket"); return 1; }

    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if(bind(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0)
    {
        perror("bind");
        return 1;
    }

    establish_connection(sock);

    if(chat) 
        chat_mode(sock);
    else 
        receive_file(sock, "received_file.txt");

    if(log_file) fclose(log_file);

    close(sock);
    return 0;
}