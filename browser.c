#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netdb.h> 
#include <stdio.h> 
#include <stdlib.h> 
#include <string.h> 
#include <sys/socket.h> 

#define MAXLINE 512 
#define PORT 80


int main(int argc, char *argv[]){ 

	
	int sockfd; 
	struct sockaddr_in servaddr; 
	char buffer[MAXLINE];
	char msg[MAXLINE];
	struct hostent *server;

  
	// socket create and varification 
	sockfd = socket(AF_INET, SOCK_STREAM, 0); 
	if (sockfd == -1) { 
		printf("socket creation failed...: %s\n",strerror(errno)); 
		exit(0); 
	} 
	else{
		printf("Socket successfully created..\n"); 
	}

	//zero out servaddr
	bzero(&servaddr, sizeof(servaddr)); 



	server = gethostbyname("www.faqs.org");
	if (server == NULL) {
		printf("no such host...: %s\n",strerror(errno));
		close(sockfd);
		exit(0);
	}

	struct in_addr **addr_list = (struct in_addr **)server->h_addr_list;

//	printf("%s\n", inet_ntoa(*addr_list[0]));

	char *server_ip = inet_ntoa(*addr_list[0]); 
 
	//assign IP, PORT 
	servaddr.sin_family = AF_INET; 
	servaddr.sin_addr.s_addr = inet_addr(server_ip); 
	servaddr.sin_port = htons(PORT); 
  
	//connect the client socket to server socket 
	if (connect(sockfd, (struct sockaddr*)&servaddr, sizeof(servaddr)) != 0) { 
		printf("connection with the server failed...: %s\n",strerror(errno)); 
		exit(0); 
	} 
	else{
		printf("connected to the server..\n"); 
	}
	

	//Prepare HTTP 1.1 request with Connection: close
	const char *request =
        "GET /faqs/index.html HTTP/1.1\r\n"
        "Host: www.faqs.org\r\n"
        "User-Agent: MyOwnBrowser 1.0\r\n"
        "Connection: close\r\n"
        "\r\n";

	//Send HTTP request
//	if (send(sockfd, request, strlen(request), 0) < 0) {
   if (write(sockfd, request, strlen(request)) < 0) {
		printf("cannot send...: %s\n",strerror(errno));
		close(sockfd);
		exit(0);
	}

	int n;
	//Receive HTTP response
//	while ((n = recv(sockfd, buffer, MAXLINE - 1, 0)) > 0) {
	while ((n = read(sockfd, buffer, MAXLINE - 1)) > 0) {
		buffer[n] = '\0';
		printf("%s", buffer);
	}   
    
	if (n < 0) {
      printf("failed to read from socket...: %s\n",strerror(errno));

	}

   printf("Closing connection\n"); 
	close(sockfd);

	return 0;
 
} 
