/*

    httpClient.h 
  
    This file is part of Multitasking Esp32 HTTP FTP Telnet servers for Arduino project: https://github.com/BojanJurca/Multitasking-Esp32-HTTP-FTP-Telnet-servers-for-Arduino
  

    Sep 9, 2026, Bojan Jurca


    Multitasking/thread-safe classes and functions: 

        inheritance:  ─────────▶                                                                                            ┌───────────────────┐
        composition:  •••••••••▶                                                                                            │ ntpClient_t       │
                                                                                                                             └───────────────────┘
                                                                                                                             ┌───────────────────┐
                                                                                        ••••••••••••••••••••••••••••••••••••▶│ httpsClient       │
                                                                                        •                                    └───────────────────┘
                                                                                        •                                    ┌───────────────────┐
                                                                                        •                           ••••••••▶│ httpClient        │
                                                                                        •                           •        └───────────────────┘
                                                                                        •                           •        ┌───────────────────┐
                                                                                        •                           ••••••••▶│ smtpClient        │
                                                                                        •                           •        └───────────────────┘
                                                                                        •                           •                                             
                                                                                        •                           •                             
┌──────────────────────┐                                                                •                  ┌────────•──────────┐                  
│ tcpServer_t          │••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••••▶│ tcpConnection_t   │                  
└──────────────────────┘                                    •                           •               •  └───────────────────┘                  
           ▲                                                •                           •               •            ▲                            
           │                                                •                           •               •            │                            
           │  ┌─────────────────┐                           •                ┌──────────────────────┐   •            │                            
           │──│ httpServer_t    │ ••••••••••••••••••••••••••••••••••••••••••▶│ tlsConnection_t      │────────────────┘                            
           │  └─────────────────┘                           •                └──────────────────────┘   •            │                            
           │           ▲                                    •                           ▲               •            │                            
           │           │                                    •                           •               •            │                            
           │           │                                    •           ┌───────────────────────────┐   •            │                            
           │  ┌──────────────────┐                          •           │ httpServer_t::webSocket_t │••••            │                            
           │  │ httpsServer_t    │                          •           └───────────────────────────┘                │                            
           │  └──────────────────┘                          •                           ▲                            │                            
           │                                                •                           │                            │                            
           │                                                •           ┌────────────────────────────────┐           │                            
           │                                                •           │ httpServer_t::httpConnection_t │           │                            
           │                                                •           └────────────────────────────────┘           │                            
           │                                                •                                                        │                            
           │  ┌──────────────────┐                          •           ┌────────────────────────────────────┐       │                            
           │──│ ftpServer_t      │•••••••••••••••••••••••••••••••••••••▶│ftpServer_t::ftpControlConnection_t │──────│                            
           │  └──────────────────┘                                      └────────────────────────────────────┘       │                            
           │                                                                                                         │                                                   
           │  ┌──────────────────┐                                      ┌───────────────────────────────────┐        │                            
           └──│ telnetServer_t   │•••••••••••••••••••••••••••••••••••••▶│telnetServer_t::telnetConnection_t │───────┘
              └──────────────────┘                                      └───────────────────────────────────┘                                    


Edit/view: https://cascii.app/e83d5                           

*/


#ifndef __HTTP_CLIENT_H__
    #define __HTTP_CLIENT_H__


    #include <WiFi.h>
    #include "tcpConnection.h"
    #include <Cstring.h>


    // ----- TUNNING PARAMETERS -----

    #ifndef HTTP_REPLY_TIME_OUT
        #define HTTP_REPLY_TIME_OUT 3                 // 3 s
    #endif
    #ifndef HTTP_REPLY_BUFFER_SIZE
        #define HTTP_REPLY_BUFFER_SIZE 1440
    #endif


    // ----- CODE -----


    class httpClient_t {
        public:

            // initializes httpReply, returns error string or "" for success
            static const char *httpRequest (String& httpReply, const char *httpServer, int httpPort = 80, const char *httpAddress = "/", const char *httpMethod = "GET", unsigned long timeOut = HTTP_REPLY_TIME_OUT) {

                if (!WiFi.isConnected () || WiFi.localIP () == IPAddress (0, 0, 0, 0))
                    return "not connected to WiFi";

                tcpConnection_t httpClient (httpServer, httpPort);
                if (*httpClient.errText ())
                    return httpClient.errText ();

                httpClient.setIdleTimeout (timeOut);

                // 1. send HTTP request
                Cstring<300> httpRequest;
                httpRequest += httpMethod;
                httpRequest += " ";
                httpRequest += httpAddress;
                httpRequest += " HTTP/1.0\r\nHost: ";
                httpRequest += httpServer;
                httpRequest += "\r\n\r\n"; // 1.0 HTTP does not know keep-alive directive - we want the server to close the connection immediatelly after sending the reply
                if (httpRequest.errorFlags ())
                    return "HTTP request too long";

                switch (httpClient.sendString (httpRequest.c_str())) {
                    case -1:  return strerror (errno);
                    case 0:   return "connection closed by peer";
                    default:  break; // OK
                }

                // 2. read HTTP reply
                httpReply = "";
                char buffer [HTTP_REPLY_BUFFER_SIZE];
                int receivedThisTime;

                while (true) { // read blocks of incoming data
                    receivedThisTime = httpClient.recv (buffer, HTTP_REPLY_BUFFER_SIZE - 1);
                    switch (receivedThisTime) {
                        case -1:    // error
                                    if (errno == 128) { // ENOTSOCK (or the client closed the connection)
                                        if (httpReply != "") {
                                            if (strstr (httpReply.c_str (), "\nContent-Length:") == nullptr) //  HTTP/1.0
                                                return ""; // success
                                            else 
                                                return "Content-Length mismatch";
                                        }
                                    }
                                    return strerror (errno);
                        case 0:     // connection closed by peer
                                    if (httpReply != "") {
                                        if (strstr (httpReply.c_str (), "\nContent-Length:") == nullptr) //  HTTP/1.0
                                            return ""; // success
                                        else 
                                            return "Content-Length mismatch";
                                    }
                                    return "connection closed by peer";
                        default:      // block arrived
                                        buffer [receivedThisTime] = 0;
                                        if (!httpReply.concat (buffer))
                                            return "Out of memory, cannot cache the server reply";

                                        // check if HTTP reply is complete
                                        const char *p = strstr (httpReply.c_str (), "\nContent-Length:");
                                        if (p) {
                                            p += 16;
                                            unsigned int contentLength;
                                            if (sscanf (p, "%u", &contentLength) == 1) {
                                                p = strstr (p, "\r\n\r\n"); // the content comes afterwards
                                                if (p && contentLength == strlen (p + 4))
                                                    return ""; // success
                                            }
                                        }
                                        // else continue reading
                                        break;
                    } // switch
                } // while       
                return ""; // never executes
            }
    };


    [[deprecated("Use static const char *httpClient_t ().httpRequest (String& httpReply, const char *httpsServer, int httpsPort, const char *httpsAddress, const char *httpsMethod, unsigned long timeOut)")]]
    inline String httpRequest (const char *httpServer, int httpPort = 80, const char *httpAddress = "/", const char *httpMethod = "GET", unsigned long timeOut = HTTP_REPLY_TIME_OUT) {
        String httpReply;
        const char *retVal = httpClient_t ().httpRequest (httpReply, httpServer, httpPort, httpAddress, httpMethod, timeOut);
        if (*retVal) // error
                return (retVal);
        return httpReply;
    }

#endif
