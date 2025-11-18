#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>         
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>          
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/time.h>       

#define RECV_BUF_SZ 4096
#define RECV_TIMEOUT_SEC 5 

static void die(const char *msg) {
    perror(msg);
    exit(EXIT_FAILURE);
}

//Printing human address for friendly normalised logging here
static void addr_to_str(const struct sockaddr *sa, char *out, size_t outlen) {
    if (sa->sa_family == AF_INET) {
        struct sockaddr_in *sin = (struct sockaddr_in*)sa;
        inet_ntop(AF_INET, &sin->sin_addr, out, outlen);
    } else if (sa->sa_family == AF_INET6) {
        struct sockaddr_in6 *sin6 = (struct sockaddr_in6*)sa;
        inet_ntop(AF_INET6, &sin6->sin6_addr, out, outlen);
    } else {
        strncpy(out, "Unknnown", outlen);
    }
}

int main(int argc, char *argv[]) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s <host> <port> \"<somethinggg>\"\n", argv[0]);
        fprintf(stderr, "Example: %s 127.0.0.1 9000 \"HYOOOOO WE HERE\"\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *host = argv[1];
    const char *port = argv[2];
    const char *message = argv[3];

    struct addrinfo hints, *res, *rp;
    int sock = -1;
    int rc;

    //AF_INET here and the actual TCP declaration just below
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;      
    hints.ai_socktype = SOCK_STREAM;  

    if ((rc = getaddrinfo(host, port, &hints, &res)) != 0) {
        fprintf(stderr, "getaddrinfo(%s,%s): %s\n", host, port, gai_strerror(rc));
        return EXIT_FAILURE;
    }

    //Trying each returned address until successfully connected
    for (rp = res; rp != NULL; rp = rp->ai_next) {
        char addrstr[INET6_ADDRSTRLEN];
        addr_to_str(rp->ai_addr, addrstr, sizeof(addrstr));
        sock = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sock == -1) {
            continue;
        }

        //Connecting with the success instance
        if (connect(sock, rp->ai_addr, rp->ai_addrlen) == 0) {
            printf("Connected to %s:%s (%s)\n", host, port, addrstr);
            break; // success
        }

        //Connection failed smh
        close(sock);
        sock = -1;
    }

    freeaddrinfo(res);

    if (sock == -1) {
        die("Unable to connect to server");
    }

    printf("Sending message: %s\n", message);
    fflush(stdout);

    //Sending message to loop until fully sent.
    size_t to_send = strlen(message);
    ssize_t sent_total = 0;
    const char *buf_ptr = message;

    while ((size_t)sent_total < to_send) {
        ssize_t n = send(sock, buf_ptr + sent_total, to_send - sent_total, 0);
        if (n == -1) {
            close(sock);
            die("send");
        }
        sent_total += n;
    }

    if (send(sock, "\n", 1, 0) == -1) {
        close(sock);
        die("send newline");
    }

    //Set a recieve timeout to prevent blocking from block() incase that activates
    struct timeval tv;
    tv.tv_sec = RECV_TIMEOUT_SEC;
    tv.tv_usec = 0;
    if (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof(tv)) == -1) {
        // Non-fatal: continue but warn.
        perror("Warning: setsockopt SO_RCVTIMEO failed");
    }

    //Recieving response
    char recv_buf[RECV_BUF_SZ + 1];
    ssize_t nrecv = recv(sock, recv_buf, RECV_BUF_SZ, 0);
    if (nrecv > 0) {
        recv_buf[nrecv] = '\0';
        printf("Received (%zd bytes):\n%s\n", nrecv, recv_buf);
    } else if (nrecv == 0) {
        printf("Server is closed\n");
    } else { 
        if (errno == EWOULDBLOCK || errno == EAGAIN) {
            printf("No response in %d seconds.\n", RECV_TIMEOUT_SEC);
        } else {
            perror("recieved");
        }
    }

    close(sock);
    return EXIT_SUCCESS;
}
