/*

    httpServer.h 
  
    This file is part of Multitasking Esp32 HTTP FTP Telnet servers for Arduino project: https://github.com/BojanJurca/Multitasking-Esp32-HTTP-FTP-Telnet-servers-for-Arduino
  

    Nov 23, 2026, Bojan Jurca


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


#pragma once
#ifndef __HTTP_SERVER_H__
    #define __HTTP_SERVER_H__


    #include "tcpServer.h"
    #include "dmesg.hpp"
    #include <Cstring.h>
    #include <sha/sha_parallel_engine.h>
    #include <mbedtls/base64.h>
    #include <mbedtls/md.h>


    // ----- TUNING PARAMETERS -----

    #define HTTP_CONNECTION_STACK_SIZE (6 * 1024)
    #define HTTP_BUFFER_SIZE 1440 // optimal TCP payload: MTU = 1500 bytes, TCP header = 20 bytes, IPv6 header = 40 bytes: 1500 - 20 - 40 = 1440
    #define HTTP_CONNECTION_TIME_OUT 3
    #define HTTP_REPLY_STATUS_MAX_LENGTH 32
    #define HTTP_REPLY_HEADER_MAX_LENGTH 300
    #define HTTP_WS_FRAME_MAX_SIZE 1440
    #define HTTP_CONNECTION_WS_TIME_OUT 300

    // ----- REPLIES -----

    #define reply400 "HTTP/1.0 400 Bad request\r\nConnection: close\r\nContent-Length:34\r\n\r\nFormat of HTTP request is invalid."
    #define reply404 "HTTP/1.0 404 Not found\r\nConnection: close\r\nContent-Length:10\r\n\r\nNot found."
    #define reply503 "HTTP/1.0 503 Service unavailable\r\nConnection: close\r\nRetry-After: 3\r\nContent-Length:40\r\n\r\nHTTP service is not available right now."
    #define reply507 "HTTP/1.0 507 Insuficient storage\r\nConnection: close\r\nContent-Length:41\r\n\r\nThe buffers of HTTP server are too small."


    // WebSocket frame types
    static constexpr byte STRING_FRAME_TYPE = 1;
    static constexpr byte BINARY_FRAME_TYPE = 2;
    static constexpr byte CLOSE_FRAME_TYPE  = 8;


    class httpServer_t : public tcpServer_t {

        friend class httpsServer_t;

        public:
            class httpConnection_t;

            class webSocket_t {

                friend class httpServer_t;
                friend class httpsServer_t;
                friend class httpConnection_t;
                friend class httpsConnection_t;

                private:

                    // transport layer abstraction: tcp or ssl
                    tcpConnection_t *__transport__ = NULL;

                    void *__fileSystem__ = NULL;
                    bool (webSocket_t::*__replyWithFileContentPtr__) () = NULL;

                    String (*__httpRequestHandlerCallback__) (const char *httpRequest, httpConnection_t *hcn);
                    void (*__wsRequestHandlerCallback__) (const char *httpRequest, webSocket_t *webSck);

                    static UBaseType_t __lastHighWaterMark__;

                    // HTTP connection related variables
                    lstd::Cstring<HTTP_BUFFER_SIZE> __httpRequestAndReplyBuffer__; // empty by default
                    lstd::Cstring<HTTP_REPLY_STATUS_MAX_LENGTH> __httpReplyStatus__ = "200 OK"; // by default
                    lstd::Cstring<HTTP_REPLY_HEADER_MAX_LENGTH> __httpReplyHeader__; // empty by default

                    // WebSocket related variables
                    byte *__recvFrameBuffer__ = NULL;
                    byte *__sendFrameBuffer__ = NULL;
                    int __bytesReceived__;
                    byte *__frameMask__;
                    int __payloadLength__;
                    byte *__payload__; // will be initialized when the header is read

                    // WebSocket functions

                    enum RECV_FRAME_STATE {
                        EMPTY = 0,                                  // frame is empty
                        READING_SHORT_HEADER = 1,
                        READING_MEDIUM_HEADER = 2,
                        READING_PAYLOAD = 3,
                        FULL = 4                                    // frame is full and waiting to be read by the calling program
                    } __recvFrameState__ = EMPTY; 

                    // Internal helpers (implemented in .cpp)
                    int __sendFrame__ (byte *buffer, size_t bufferSize, byte frameType);
                    static char *stristr (const char *haystack, const char *needle);
                    void __runConnectionTask__ ();
                    #ifdef __THREAD_SAFE_FS__
                        bool __replyWithFileContent__ ();
                    #endif

                public:
                    webSocket_t (tcpConnection_t* transport,
                                 void *FileSystem,
                                 bool (webSocket_t::*replyWithFileContentPtr) (),
                                 String (*httpRequestHandlerCallback) (const char *httpRequest, httpConnection_t *hcn),
                                 void (*wsRequestHandlerCallback) (const char *httpRequest, webSocket_t *webSck));

                    virtual ~webSocket_t ();

                    // HTTP helpers
                    char *getHttpRequest ();
                    lstd::Cstring<300> getHttpRequestHeaderField (const char *fieldName);
                    lstd::Cstring<300> getHttpRequestCookie (const char *cookieName);
                    void setHttpReplyStatus (const char *status);
                    void setHttpReplyHeaderField (lstd::Cstring<300> fieldName, lstd::Cstring<300> fieldValue);
                    void setHttpReplyCookie (lstd::Cstring<300> cookieName, lstd::Cstring<300> cookieValue, time_t expires = 0, lstd::Cstring<300> path = "/", bool secure = false, bool httpOnly = false, const char *sameSite = "Lax");

                    // implement entire tcpConnection_t interface (except recv... and send... which are specific for webSocket_t) through __transport__ pointer
                    operator bool () { return __transport__; }

                    virtual int recvBlock (void *buf, size_t len);
                    virtual int sendBlock (void *buf, size_t len);
                    virtual int recvString (char *buf, size_t len);
                    virtual int sendString (const char *buf);
                    virtual int peek ();

                    virtual void close () { __transport__->close (); }

                    int  getSocket () { return __transport__->getSocket (); }
                    char *getClientIP () { return __transport__->getClientIP (); }
                    char *getServerIP () { return __transport__->getServerIP (); }

                    time_t getIdleTimeout () { return __transport__->getIdleTimeout (); }
                    void setIdleTimeout (time_t seconds) { __transport__->setIdleTimeout (seconds); }
                    void stillActive () { __transport__->stillActive (); }
                    bool idleTimeout () { return __transport__->idleTimeout (); }

                    virtual const char *cipherName () { return "None"; }
            };

            /*
                This is rather unusual class hierarhy. Normally webSocket calss would inherit from httpConnection and add some additional functions to it but here is just the other way arround.
                The reason for this is that once the instance (say httpConnection) is already created we can not extend it to its inherited class (say webSocket), but we can always do the
                other way arround. The implementation is easier this way.
            */

            class httpConnection_t : public webSocket_t {
                // implement entire tcpConnection_t interface through __transport__ pointer

                int recvBlock (void *buf, size_t len) { return __transport__->recvBlock (buf, len); }
                int sendBlock (void *buf, size_t len) { return __transport__->sendBlock (buf, len); }
                int recvString (char *buf, size_t len, const char *endingString) { return __transport__->recvString (buf, len, endingString); }
                int sendString (const char *buf) { return __transport__->sendString (buf); }
                int peek (void *buf, size_t len) { return __transport__->peek (buf, len); }
            };


    private:

        void *__fileSystem__ = NULL;
        bool (webSocket_t::*__replyWithFileContentPtr__) () = NULL;
        
        String (*__httpRequestHandlerCallback__) (const char *httpRequest, httpConnection_t *hcn);
        void (*__wsRequestHandlerCallback__) (const char *httpRequest, webSocket_t *webSck);


    public: 

        httpServer_t (String (*httpRequestHandlerCallback) (const char *httpRequest, httpServer_t::httpConnection_t *hcn) = NULL,
                               void (*wsRequestHandlerCallback) (const char *httpRequest, httpServer_t::webSocket_t *webSck) = NULL,
                               int serverPort = 80,
                               bool (*firewallCallback) (char *clientIP, char *serverIP) = NULL,
                               bool runListenerInItsOwnTask = true
                     ) : tcpServer_t (serverPort, firewallCallback, runListenerInItsOwnTask),
                                      __httpRequestHandlerCallback__ (httpRequestHandlerCallback),
                                      __wsRequestHandlerCallback__ (wsRequestHandlerCallback) {
                        #ifdef __THREAD_SAFE_FS__
                            // this part will not compile with .cpp

                            #ifdef __THREAD_SAFE_FS__ // if threadSafeFS wrapper is included ...
                                #if TSFS_FS_COUNT == 1 // and there is only one file system wrapped ...
                                    __fileSystem__ = &tsfs; // then tsfs is defined so we can use it as a file system that telnetServer will use

                                    // get address of a function that handles files
                                    __replyWithFileContentPtr__ = &webSocket_t::__replyWithFileContent__;

                                    // create directory structure and default index.html
                                    if (!tsfs.isDirectory ("/var/www/html")) {
                                        tsfs.mkdir ("/var");
                                        tsfs.mkdir ("/var/www");
                                        tsfs.mkdir ("/var/www/html");
                                        if (!tsfs.isDirectory ("/var/www/html"))
                                            lstd::cout << ( dmesgQueue << "[httpServer.h," << __LINE__ << "] " "can't create /var/www/html" );
                                    }
                                    if (!tsfs.isFile ("/var/www/html/index.html")) {
                                        threadSafeFS::File f = tsfs.open ("/var/www/html/index.html", "w");
                                        if (f) {
                                            f.print ("<!DOCTYPE html>\r\n"
                                                     "<html lang='en'>\r\n"
                                                     "   <head>\r\n"
                                                     "      <meta charset='UTF-8'>\r\n"
                                                     "      <title>Hello world!</title>\r\n"
                                                     "   </head>\r\n"
                                                     "   <body>\r\n"
                                                     "      <h1>Hello world!</h1>\r\n"
                                                     "   </body>\r\n"
                                                     "</html>");
                                            f.close ();
                                        }
                                    }
                                #endif
                            #endif
                        #endif
        }

        #ifdef __THREAD_SAFE_FS__
            // this part will not compile with .cpp

            // constructor with a file system
            httpServer_t (threadSafeFS::FS& fileSystem,
                          String (*httpRequestHandlerCallback) (const char *httpRequest, httpConnection_t *hcn) = NULL,
                          void (*wsRequestHandlerCallback) (const char *httpRequest, webSocket_t *webSck) = NULL,
                          int serverPort = 80,
                          bool (*firewallCallback) (char *clientIP, char *serverIP) = NULL,
                          bool runListenerInItsOwnTask = true) : tcpServer_t (serverPort, firewallCallback, runListenerInItsOwnTask),
                                                                 __fileSystem__ (&fileSystem),
                                                                 __httpRequestHandlerCallback__ (httpRequestHandlerCallback),
                                                                 __wsRequestHandlerCallback__ (wsRequestHandlerCallback) {
                if (__fileSystem__) {
                    // get address of a function that handles files
                    __replyWithFileContentPtr__ = &webSocket_t::__replyWithFileContent__;

                    // create directory structure and default index.html
                    if (!fileSystem.isDirectory ("/var/www/html")) {
                        fileSystem.mkdir ("/var");
                        fileSystem.mkdir ("/var/www");
                        fileSystem.mkdir ("/var/www/html");
                        if (!fileSystem.isDirectory ("/var/www/html"))
                            lstd::cout << ( dmesgQueue << "[httpServer.h," << __LINE__ << "] " "can't create /var/www/html" );
                    }
                    if (!fileSystem.isFile ("/var/www/html/index.html")) {
                        threadSafeFS::File f = fileSystem.open ("/var/www/html/index.html", "w");
                        if (f) {
                            f.print ("<!DOCTYPE html>\n"
                                     "<html lang='en'>\n"
                                     "   <head>\n"
                                     "      <meta charset='UTF-8'>\n"
                                     "      <title>Hello world!</title>\n"
                                     "   </head>\n"
                                     "   <body>\n"
                                     "      <h1>Hello world!</h1>\n"
                                     "   </body>\n"
                                     "</html>");
                            f.close ();
                        }
                    }
                }
            }

        #endif

        tcpConnection_t *__createConnectionInstance__ (int connectionSocket, char *clientIP, char *serverIP) override;

        // accept any connection, the client will get notified in __createConnectionInstance__
        inline tcpConnection_t *accept () __attribute__((always_inline)) {             
            if (heap_caps_get_largest_free_block (MALLOC_CAP_INTERNAL) < HTTP_CONNECTION_STACK_SIZE) { 
                // There is not a memory block large enough evailable to start new task that would handle the new connection.
                // If we ::accept () the connection now we would only have to report503 "HTTP/1.0 503 Service unavailable
                // to the client later. But if we don't call ::accept () now the incoming connection will wait for a while,
                // and perhaps get ::acceptted () a few moments later 
                return NULL;
            } else {
                return tcpServer_t::accept (); 
            }
        }

    };


    #ifdef __THREAD_SAFE_FS__
        // this part will not compile with .cpp

        // called only from __runConnectionTask__ ()
        bool httpServer_t::webSocket_t::__replyWithFileContent__ () {
            threadSafeFS::FS *fileSystem = (threadSafeFS::FS *) __fileSystem__;
            if (!fileSystem) return false; // shouldn't happen but check anyway

            bool browserAcceptsGzip = (getHttpRequestHeaderField ("Accept-Encoding").indexOf ("gzip") >= 0);

            if (fileSystem->mounted ()) {
                if (strstr (__httpRequestAndReplyBuffer__.c_str (), "GET ") == __httpRequestAndReplyBuffer__.c_str ()) {
                    char *p = strstr (__httpRequestAndReplyBuffer__.c_str () + 4, " ");
                    if (p) {
                        *p = 0;
                        // get file name from HTTP request
                        lstd::Cstring<300>fileName = *(__httpRequestAndReplyBuffer__.c_str () + 4) == '/' ? (__httpRequestAndReplyBuffer__.c_str () + 5) : (__httpRequestAndReplyBuffer__.c_str () + 4);
                        int q = fileName.indexOf ("?"); if (q >= 0) fileName [q] = 0;
                        if (fileName == "") fileName = "index.html";
                        fileName = lstd::Cstring<300>("/var/www/html/") + fileName.c_str ();

                        // if Content-type was not provided in __httpRequestHandlerCallback__ try guessing what it is
                        if (!strstr (__httpReplyHeader__.c_str (), "Content-Type")) { 
                                 if (fileName.endsWith (".bmp"))                                        setHttpReplyHeaderField ("Content-Type", "image/bmp");
                            else if (fileName.endsWith (".css"))                                        setHttpReplyHeaderField ("Content-Type", "text/css");
                            else if (fileName.endsWith (".csv"))                                        setHttpReplyHeaderField ("Content-Type", "text/csv");
                            else if (fileName.endsWith (".gif"))                                        setHttpReplyHeaderField ("Content-Type", "image/gif");
                            else if (fileName.endsWith (".htm") || fileName.endsWith (".html"))         setHttpReplyHeaderField ("Content-Type", "text/html");
                            else if (fileName.endsWith (".htm.gz") || fileName.endsWith (".html.gz"))   setHttpReplyHeaderField ("Content-Type", "text/html");
                            else if (fileName.endsWith (".jpg") || fileName.endsWith (".jpeg"))         setHttpReplyHeaderField ("Content-Type", "image/jpeg");
                            else if (fileName.endsWith (".js"))                                         setHttpReplyHeaderField ("Content-Type", "text/javascript");
                            else if (fileName.endsWith (".json"))                                       setHttpReplyHeaderField ("Content-Type", "application/json");
                            else if (fileName.endsWith (".mpeg"))                                       setHttpReplyHeaderField ("Content-Type", "video/mpeg");
                            else if (fileName.endsWith (".pdf"))                                        setHttpReplyHeaderField ("Content-Type", "application/pdf");
                            else if (fileName.endsWith (".png"))                                        setHttpReplyHeaderField ("Content-Type", "image/png");
                            else if (fileName.endsWith (".tif") || fileName.endsWith (".tiff"))         setHttpReplyHeaderField ("Content-Type", "image/tiff");
                            else if (fileName.endsWith (".txt"))                                        setHttpReplyHeaderField ("Content-Type", "text/plain");
                            // ... add more if needed but Contet-Type can often be omitted without problems ...
                        }

                        threadSafeFS::File f;
                        // check if there is a compressed .gz file available
                        if (fileName.endsWith (".gz")) {
                            // browser requested a .gz file
                            setHttpReplyHeaderField ("Content-Encoding", "gzip");
                            f = fileSystem->open (fileName, "r");
                        } else {

                            // if the browser accepts gzip
                            if (browserAcceptsGzip) {
                                if (fileSystem->exists (fileName + ".gz")) {
                                    fileName += ".gz";
                                    // browser accepts .gz and .gz exists
                                    f = fileSystem->open (fileName, "r");
                                    if (f) {
                                        // .gz opened
                                        setHttpReplyHeaderField ("Content-Encoding", "gzip");
                                    } else {
                                        // no, try opening uncompressed fileName
                                        f = fileSystem->open (fileName, "r");
                                    }
                                } else {
                                    // browser accepts .gz but it doesn't exist, open uncompressed file
                                    f = fileSystem->open (fileName, "r");
                                }
                            } else {
                                // browser doesn't accept .gz, open uncompressed fileName
                                f = fileSystem->open (fileName, "r");
                            }
                        }

                        if (f && !f.isDirectory ()) {                               
                            if (__httpReplyHeader__.errorFlags ()) {
                                f.close ();
                                lstd::cout << ( dmesgQueue << "[httpServer.h," << __LINE__ << "] " "HTTP reply header buffer too small" );
                                __transport__->sendString (reply507);
                                return true;
                            }

                            // construct the whole HTTP reply from differrent pieces and send it to client (browser)
                            // if the reply is short enough send it in one block,
                            // if not send header first and then the content, so we won't have to move hughe blocks of data
                            unsigned long httpReplyContentLen = f.size ();
                            __httpRequestAndReplyBuffer__ = "";
                            __httpRequestAndReplyBuffer__ += "HTTP/1.1 ";
                            __httpRequestAndReplyBuffer__ += __httpReplyStatus__.c_str ();
                            __httpRequestAndReplyBuffer__ += "\r\n";
                            __httpRequestAndReplyBuffer__ += __httpReplyHeader__.c_str ();
                            __httpRequestAndReplyBuffer__ += "Content-Length: ";
                            __httpRequestAndReplyBuffer__ += httpReplyContentLen; 
                            __httpRequestAndReplyBuffer__ += "\r\n\r\n";

                            unsigned long httpReplyHeaderLen = __httpRequestAndReplyBuffer__.length ();

                            // can not happen due to the difference in lengths, we can skip checking:
                            // if (ths->__httpRequestAndReplyBuffer__.error ()) {
                            //    dmesg ("[httpConn] __httpRequestAndReplyBuffer__ too small");
                            //    sendAll (ths->__connectionSocket__, reply507, HTTP_CONNECTION_TIME_OUT);
                            //    goto endOfConnection;
                            // }

                            int bytesToReadThisTime = min (httpReplyContentLen, HTTP_BUFFER_SIZE - httpReplyHeaderLen); 
                            int bytesReadThisTime = f.read ((uint8_t *) &__httpRequestAndReplyBuffer__ [httpReplyHeaderLen], bytesToReadThisTime);

                            __httpRequestAndReplyBuffer__ [HTTP_BUFFER_SIZE] = 0;
                            if (__transport__->sendBlock (__httpRequestAndReplyBuffer__.c_str(), httpReplyHeaderLen + bytesReadThisTime) <= 0) {
                                f.close ();
                                lstd::cout << ( dmesgQueue << "[httpServer.h," << __LINE__ << "] " "send failed" );
                                return true;
                            }
                    
                            int bytesSent = bytesReadThisTime; // already sent
                            while (bytesSent < httpReplyContentLen) {
                                bytesToReadThisTime = min (httpReplyContentLen - bytesSent, (unsigned long) HTTP_BUFFER_SIZE);
                                bytesReadThisTime = f.read ((uint8_t *) &__httpRequestAndReplyBuffer__ [0], (unsigned long) bytesToReadThisTime);

                                delay (10); // WiFi STAtion sometimes disconnects at heavy load - maybe giving it some time would make things better? 
                                if (!bytesReadThisTime) {
                                    f.close ();
                                    lstd::cout << ( dmesgQueue << "[httpServer.h," << __LINE__ << "] " "can't read " << fileName );
                                    return true;
                                }
                
                                if (__transport__->sendBlock (__httpRequestAndReplyBuffer__.c_str(), bytesReadThisTime) <= 0) {
                                    f.close ();
                                    // lstd::cout << ( dmesgQueue << "[httpServer.h," << __LINE__ << "] " "send error " << __transport__->errNo() << ", " << __transport__->errText() );
                                    lstd::cout << "[httpServer.h," << __LINE__ << "] " "send error " << __transport__->errNo() << ", " << __transport__->errText() << lstd::endl;
                                    return true;
                                }
                                bytesSent += bytesReadThisTime; // already sent
                            }
                            // HTTP reply sent
                            f.close ();                                   
                            return true;

                        } // if file is open

                    }
                }
            }

            return false;
        }

    #endif

#endif
