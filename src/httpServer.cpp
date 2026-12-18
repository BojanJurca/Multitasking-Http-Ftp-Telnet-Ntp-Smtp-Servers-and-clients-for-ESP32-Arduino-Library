/*

    httpServer.cpp
  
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


#include "httpServer.h"


// ----- httpServer_t::webSocket_t implementation -----

// static member initialization
UBaseType_t httpServer_t::webSocket_t::__lastHighWaterMark__ = HTTP_CONNECTION_STACK_SIZE;


// ----- websocket_t implementation -----

httpServer_t::webSocket_t::webSocket_t (
    tcpConnection_t* transport,
    void *fileSystem,
    bool (webSocket_t::*replyWithFileContentPtr) (),
    String (*httpRequestHandlerCallback) (const char *httpRequest, httpConnection_t *hcn),
    void (*wsRequestHandlerCallback) (const char *httpRequest, webSocket_t *webSck)
) : __transport__ (transport), 
    __fileSystem__ (fileSystem), 
    __replyWithFileContentPtr__ (replyWithFileContentPtr),
    __httpRequestHandlerCallback__ (httpRequestHandlerCallback),
    __wsRequestHandlerCallback__ (wsRequestHandlerCallback)
{}

httpServer_t::webSocket_t::~webSocket_t () {
    if (__recvFrameBuffer__) { // assuming WebSocket connection has been established
        __sendFrame__ (NULL, 0, CLOSE_FRAME_TYPE); // try sending closing WebSocket frame to the browser
        free (__recvFrameBuffer__);              
    }

    delete __transport__;
}

char *httpServer_t::webSocket_t::getHttpRequest () {
    return __httpRequestAndReplyBuffer__.c_str ();
}

lstd::Cstring<300> httpServer_t::webSocket_t::getHttpRequestHeaderField (const char *fieldName) {
    char *p = strstr (__httpRequestAndReplyBuffer__.c_str(), fieldName);
    if (p && p != __httpRequestAndReplyBuffer__.c_str() && *(p - 1) == '\n' && *(p + strlen (fieldName)) == ':') { // p points to fieldName in HTTP request
        p += strlen (fieldName) + 1; 
        while (*p == ' ') 
            p++; // p points to field value in HTTP request
        lstd::Cstring<300> s; 
        while (*p >= ' ') 
            s += *(p ++);
        return s;
    }
    return "";
}

lstd::Cstring<300> httpServer_t::webSocket_t::getHttpRequestCookie (const char *cookieName) {
    char *p = strstr (__httpRequestAndReplyBuffer__.c_str(), (char *) "\nCookie:"); // find cookie field name in HTTP header          
    if (p) {
        p = strstr (p, cookieName); // find cookie name in HTTP header
        if (p && p != __httpRequestAndReplyBuffer__.c_str() && *(p - 1) == ' ' && *(p + strlen (cookieName)) == '=') {
            p += strlen (cookieName) + 1; while (*p == ' ' || *p == '=' ) p++; // p points to cookie value in HTTP request
            lstd::Cstring<300> s; while (*p > ' ' && *p != ';') s += *(p ++);
            return s;
        }
    }
    return "";
}

void httpServer_t::webSocket_t::setHttpReplyStatus (const char *status) {
    __httpReplyStatus__ = status;
}

void httpServer_t::webSocket_t::setHttpReplyHeaderField (lstd::Cstring<300> fieldName, lstd::Cstring<300> fieldValue) {
    __httpReplyHeader__ += fieldName;
    __httpReplyHeader__ +=  + ": ";
    __httpReplyHeader__ += fieldValue;
    __httpReplyHeader__ += "\r\n"; 
}

void httpServer_t::webSocket_t::setHttpReplyCookie (lstd::Cstring<300> cookieName, lstd::Cstring<300> cookieValue, time_t expires, lstd::Cstring<300> path, bool secure, bool httpOnly, const char *sameSite) {
    char e [50] = "";
    if (expires) {
        if (expires < 1600000000) { // 1600000000 ~2020
            lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "can't set cookie expiration time for the time has not been set yet" );
        }
        struct tm st;
        gmtime_r (&expires, &st);
        strftime (e, sizeof (e), ";Expires=%a, %d %b %Y %H:%M:%S GMT", &st);
    }
    // save whole fieldValue into cookieName to save stack space
    cookieName += "=";
    cookieName += cookieValue;
    cookieName += ";Path=";
    cookieName += path;
    cookieName += e;
    if (secure)
        cookieName += ";Secure";
    if (httpOnly)
        cookieName += ";HttpOnly";
    if (sameSite && *sameSite) {
        cookieName += ";SameSite=";
        cookieName += sameSite;
    }
    if (cookieName.errorFlags ()) {
        lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "not enough space to set cookie" );
    }
    setHttpReplyHeaderField ("Set-Cookie", cookieName);
}

int httpServer_t::webSocket_t::recvBlock (void *buf, size_t len) {
    while (true) {
        switch (peek ()) {
            case 0:                 break;  // not read yet, continue waiting
            case BINARY_FRAME_TYPE: __recvFrameState__ = EMPTY; 
                                    memcpy (buf, __payload__, min (__payloadLength__, (int) len));
                                    return __payloadLength__; 
            default:                return -1; // error, wrong frame type, ...
        }
        delay (1);
    }
    return 0; // never executes
}

int httpServer_t::webSocket_t::sendBlock (void *buf, size_t len) {
    return __sendFrame__ ((byte *) buf, len, BINARY_FRAME_TYPE);
}

int httpServer_t::webSocket_t::recvString (char *buf, size_t len) {
    while (true) {
        switch (peek ()) {
            case 0:                 break;  // not read yet, continue waiting
            case STRING_FRAME_TYPE: __recvFrameState__ = EMPTY;
                                    len = min (__payloadLength__, (int) len - 1);
                                    memcpy (buf, __payload__, len);
                                    buf [len] = 0;
                                    return len;
            default:                return 0; // error, wrong frame type, ...
        }
        delay (1);
    }
    return 0; // ever executes
}

int httpServer_t::webSocket_t::sendString (const char *buf) {
    return __sendFrame__ ((byte *) buf, strlen (buf), STRING_FRAME_TYPE);
}

// returns the type of the frame received or 0 if the frame has not arrived (yet completely), -1 in case of error
int httpServer_t::webSocket_t::peek () {
    switch (__recvFrameState__) {
        case EMPTY:                     {
                                            // prepare data structure for the first read operation
                                            __bytesReceived__ = 0;
                                            __recvFrameState__ = READING_SHORT_HEADER;
                                            [[fallthrough]]; // continue reading immediately
                                        }
        case READING_SHORT_HEADER:      { 
                                            // check socket if data is pending to be read
                                            switch (__transport__->peek (__recvFrameBuffer__, 6)) {
                                                case -1:    // error
                                                            return -1;
                                                case 0:     // no data is available
                                                            return 0;
                                                default:    break; // continue
                                            }
                                            // read 6 bytes of short header
                                            __transport__->recvBlock (__recvFrameBuffer__ + __bytesReceived__, 6 - __bytesReceived__); // can't fail now

                                            // check if this frame type is supported
                                            if (!(__recvFrameBuffer__ [0] & 0b10000000)) { // check if fin bit is set
                                                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "websocket frame type not supported" );
                                                return -1;
                                            }

                                            // read frame type
                                            byte frameType = __recvFrameBuffer__ [0] & 0b00001111; // check opcode, 1 = text, 2 = binary, 8 = close, ...
                                            if (frameType == CLOSE_FRAME_TYPE)
                                                return CLOSE_FRAME_TYPE;

                                            if (frameType != STRING_FRAME_TYPE && frameType != BINARY_FRAME_TYPE) {
                                                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "websocket frame type not supported" );
                                                return -1;
                                            } 
                                            // NOTE: after this point only TEXT and BINRY frames are processed!
                                            
                                            // check payload length that also determines frame type
                                            __payloadLength__ = __recvFrameBuffer__ [1] & 0b01111111; // byte 1: mask bit is always 1 for packets that come from browsers, cut it off
                                            if (__payloadLength__ <= 125) { // short payload
                                                __frameMask__ = __recvFrameBuffer__ + 2; // bytes 2, 3, 4, 5
                                                __payload__  = __recvFrameBuffer__ + 6; // skip 6 bytes of header, note that __recvFrameBuffer__ is large enough
                                                // continue with reading payload immediatelly
                                                __recvFrameState__ = READING_PAYLOAD;
                                                goto readingPayload;
                                            } else if (__payloadLength__ == 126) { // 126 means medium payload, read additional 2 bytes of header
                                                __recvFrameState__ = READING_MEDIUM_HEADER;
                                                // continue reading immediately
                                            } else { // 127 means large data block - not supported since ESP32 doesn't have enough memory
                                                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "websocket frame type not supported" );
                                                return -1;
                                            }
                                        }
                                        [[fallthrough]];
            case READING_MEDIUM_HEADER: {
                                            // we don't have to repeat the checking already done in short header case, just read additional 2 bytes and update the data structure
                                            // read additional 2 bytes (8 altogether) bytes of medium header
                                            switch (__transport__->peek (__recvFrameBuffer__ + 6, 2)) {
                                                case -1:    // error
                                                            return -1;
                                                case 0:     // no data is available
                                                            return 0;
                                                default:    break; // continue
                                            }
                                            // read additional 2 bytes of header
                                            __transport__->recvBlock (__recvFrameBuffer__ + __bytesReceived__, 8 - __bytesReceived__); // can't fail now

                                            // correct internal structure for reading into extended buffer and continue immediately
                                            __payloadLength__ = __recvFrameBuffer__ [2] << 8 | __recvFrameBuffer__ [3];
                                            __frameMask__ = __recvFrameBuffer__ + 4; // bytes 4, 5, 6, 7
                                            __payload__ = __recvFrameBuffer__ + 8; // skip 8 bytes of header, check if __readFrame is large enough:
                                            if (__payloadLength__ > HTTP_WS_FRAME_MAX_SIZE - 8) {
                                                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "websocket buffer too small" );
                                                return -1;
                                            }
                                            __recvFrameState__ = READING_PAYLOAD;
                                            [[fallthrough]]; // continue with reading payload immediatelly
                                        }
            case READING_PAYLOAD:
        readingPayload:
                                        {
                                            __bytesReceived__ = 0; // reset the counter, count only payload from now on
                                            // read all the payload bytes if possible
                                            int i = __transport__->recvBlock (__payload__ + __bytesReceived__, __payloadLength__ - __bytesReceived__);
                                            if (i <= 0)
                                                return -1;
                                            __bytesReceived__ += i;
                                            if (__bytesReceived__ != __payloadLength__) 
                                                return 0;

                                            // all is read, decode (unmask) the data
                                            for (int i = 0; i < __payloadLength__; i++)
                                                __payload__ [i] ^= __frameMask__ [i % 4];
                                            // conclude payload with 0 in case this is going to be interpreted as text - like C string
                                            __payload__ [__payloadLength__] = 0;
                                            __recvFrameState__ = FULL;     // stop reading until buffer is read by the calling program
                                            return __recvFrameBuffer__ [0] & 0b00001111; // check opcode, 1 = text, 2 = binary, 8 = close, ...
                                        }

            case FULL:                  // return immediately, there is no space left to read additional incoming data
                                        return __recvFrameBuffer__ [0] & 0b00001111; // check opcode, 1 = text, 2 = binary, 8 = close, ...
        }
        // for every case that has not been handeled earlier return not available
        return 0;
}

int httpServer_t::webSocket_t::__sendFrame__ (byte *buffer, size_t bufferSize, byte frameType) {
    if (bufferSize > 0xFFFF) { // this size fits in large frame size - not supported here
        lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "websocket large frame size is not supported" );
        return 0;
    } 
    // byte *frame = NULL;
    if (bufferSize > HTTP_WS_FRAME_MAX_SIZE - 4) { // 4 bytes are needed for header
        lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "websocket frame sizes > " << HTTP_WS_FRAME_MAX_SIZE - 4 << " are not supported" );
        return 0;                         
    }           
    int sendFrameSize;
    if (bufferSize > 125) { // medium frame size
        // frame type
        __sendFrameBuffer__ [0] = 0b10000000 | frameType; // set FIN bit and frame data type
        __sendFrameBuffer__ [1] = 126; // medium frame size, without masking (we won't do the masking, we won't set the MASK bit)
        __sendFrameBuffer__ [2] = bufferSize >> 8; // / 256;
        __sendFrameBuffer__ [3] = bufferSize; // % 256;
        memcpy (__sendFrameBuffer__ + 4, buffer, bufferSize);  
        sendFrameSize = bufferSize + 4;
    } else { // small frame size
        __sendFrameBuffer__ [0] = 0b10000000 | frameType; // set FIN bit and frame data type
        __sendFrameBuffer__ [1] = bufferSize; // small frame size, without masking (we won't do the masking, we won't set the MASK bit)
        if (bufferSize) memcpy (__sendFrameBuffer__ + 2, buffer, bufferSize);  
        sendFrameSize = bufferSize + 2;
    }
    if (__transport__->sendBlock (__sendFrameBuffer__, sendFrameSize) != sendFrameSize)
        return 0;
    return (int) bufferSize;
}

char* httpServer_t::webSocket_t::stristr (const char *haystack, const char *needle) { 
    if (!haystack || !needle) return NULL; // nonsense
    int n = strlen (haystack) - strlen (needle) + 1;
    for (int i = 0; i < n; i++) {
        int j = i;
        int k = 0;
        char hChar, nChar;
        bool match = true;
        while (*(needle + k)) {
            hChar = *(haystack + j); if (hChar >= 'a' && hChar <= 'z') hChar -= 32; // convert to upper case
            nChar = *(needle + k); if (nChar >= 'a' && nChar <= 'z') nChar -= 32; // convert to upper case
            if (hChar != nChar && nChar) {
                match = false;
                break;
            }
            j ++;
            k ++;
        }
        if (match) return (char *) haystack + i; // match!
    }
    return NULL; // no match
}

void httpServer_t::webSocket_t::__runConnectionTask__ () {

    // ----- this is where HTTP connection starts, the socket is already opened -----

    bool keepAlive;
    do { // while keepAlive

        // 1. read the request
        switch (__transport__->recvString (__httpRequestAndReplyBuffer__.c_str(), HTTP_BUFFER_SIZE, "\r\n\r\n")) {
            case -1:                // error
            case 0:                 // connection closed by peer
                                    return;
            case HTTP_BUFFER_SIZE:  // buffer full but end of request did not arrive
                                    lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "HTTP connection buffer too small for " << __httpRequestAndReplyBuffer__ );
                                    __transport__->sendString (reply507);
                                    return;
            default:                break; // continue
        }

        // connection: keep-alive?
        #if CONFIG_IDF_TARGET_ESP32S2
            keepAlive = false; // ESP32 S2 has limited memory
        #else
            keepAlive = (strstr (__httpRequestAndReplyBuffer__.c_str(), "Connection: keep-alive") != NULL);
        #endif

        // 2. is it a websocket request?
        if (strstr (__httpRequestAndReplyBuffer__.c_str(), "Upgrade: websocket")) {

            // a. change timeout for WebSocket
            setIdleTimeout (HTTP_CONNECTION_WS_TIME_OUT);

            // b. get additional memory for frame buffers
            __recvFrameBuffer__ = (byte *) malloc (2 * HTTP_WS_FRAME_MAX_SIZE);
            if (!__recvFrameBuffer__) {
                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " " WS connection out of memory" );
                return;                                  
            }
            __sendFrameBuffer__ = __recvFrameBuffer__ + HTTP_WS_FRAME_MAX_SIZE;

            // c. do the handshake with the browser so it would consider webSocket connection established
            char *i = strstr (__httpRequestAndReplyBuffer__.c_str(), "Sec-WebSocket-Key: ");
            if (i) {             
                i += 19;
                char *j = strstr (i, "\r\n");
                if (j) {
                    if (j - i <= 24) { // Sec-WebSocket-Key is not supposed to exceed 24 characters
                        char key [25]; 
                        memcpy (key, i, j - i); 
                        key [j - i] = 0; 
                        // calculate Sec-WebSocket-Accept
                        char s1 [64]; 
                        strcpy (s1, key); 
                        strcat (s1, (char *) "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"); 
                        #define SHA1_RESULT_SIZE 20
                        unsigned char s2 [SHA1_RESULT_SIZE]; 
                        esp_sha (SHA1, (unsigned char *) s1, strlen (s1), s2);
                        #define WS_CLIENT_KEY_LENGTH 24
                        size_t olen = WS_CLIENT_KEY_LENGTH;
                        char s3 [32];
                        mbedtls_base64_encode ((unsigned char *) s3, 32, &olen, s2, SHA1_RESULT_SIZE);
                        // compose websocket accept response and send it back to the client
                        char buffer  [255]; // 255 will do
                        sprintf (buffer, "HTTP/1.1 101 Switching Protocols \r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", s3);
                        if (__transport__->sendString (buffer) <= 0)
                            return;
                    } else { // |key| > 24
                        lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "WS request key too long" );
                        return;
                    }
                } else { // j == NULL
                    lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "WS request without key" );
                    return;
                }

                // d. call __wsRequestHandlerCallback__
                if (__wsRequestHandlerCallback__) {
                    __wsRequestHandlerCallback__ (__httpRequestAndReplyBuffer__.c_str(), this);
                } else {
                    lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "wsRequestHandlerCallback was not provided to handle websocket" );
                    return;
                }

            } else { // i == NULL
                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "WS request without key" );
            }
            return;
        }

        // 3. will httpRequestHandlerCallback function provide (content part of) the reply?
        String httpReplyContent ("");
        if (__httpRequestHandlerCallback__) {
            /// httpReplyContent = __httpRequestHandlerCallback__ (__httpRequestAndReplyBuffer__, (httpConnection_t *) this);
            String tmpContent (__httpRequestHandlerCallback__ (__httpRequestAndReplyBuffer__.c_str(), (httpConnection_t *) this));
            if (!tmpContent) { // out of memory
                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "HTTP connection out of memory" );
                __transport__->sendString (reply503);
                return;
            }
            // httpReplyContent = tmpContent;
            // std::swap (httpReplyContent, tmpContent);    
            /*
            char tmp [sizeof (String)];
            #if defined(__GNUC__) && __GNUC__ >= 8
                #pragma GCC diagnostic push
                #pragma GCC diagnostic ignored "-Wclass-memaccess"
            #endif
                memcpy (tmp, &tmpContent, sizeof (String));
                memcpy (&tmpContent, &httpReplyContent, sizeof (String));
                memcpy (&httpReplyContent, tmp, sizeof (String));
            #if defined(__GNUC__) && __GNUC__ >= 8
                #pragma GCC diagnostic pop
            #endif
            */
            httpReplyContent = std::move(tmpContent);
        }

        if (httpReplyContent != "") {

            // if content-type was not provided with __httpRequestHandlerCallback__ try guessing what it is
            if (!strstr (__httpReplyHeader__.c_str(), "Content-Type")) {
                if (stristr ((char *) httpReplyContent.c_str (), "<HTML")) {
                    setHttpReplyHeaderField ("Content-Type", "text/html");
                } else if (strstr ((char *) httpReplyContent.c_str (), "{")) {
                    setHttpReplyHeaderField ("Content-Type", "application/json");
                // ... add more if needed
                } else {
                    setHttpReplyHeaderField ("Content-Type", "text/plain");
                }
            }
            if (__httpReplyHeader__.errorFlags ()) {
                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "HTTP connection header reply buffer too small" );
                __transport__->sendString (reply507);
                return;
            }

            #if CONFIG_IDF_TARGET_ESP32S2
                setHttpReplyHeaderField ("Connection", "close"); // ESP32 S2 has limited memory
            #else
                if (heap_caps_get_largest_free_block (MALLOC_CAP_INTERNAL) < HTTP_CONNECTION_STACK_SIZE) // there is not a memory block large enough evailable to start new task that would handle the new connection
                    setHttpReplyHeaderField ("Connection", "close");
            #endif

            // construct the whole HTTP reply from differrent pieces and send it to the client (browser)
            // if the reply is short enough send it in one block, 
            // if not send header first and then the content, so we won't have to move hugh blocks of data
            __httpRequestAndReplyBuffer__ = "";
            __httpRequestAndReplyBuffer__ += "HTTP/1.1 ";
            __httpRequestAndReplyBuffer__ += __httpReplyStatus__.c_str ();
            __httpRequestAndReplyBuffer__ += "\r\n";
            __httpRequestAndReplyBuffer__ += __httpReplyHeader__.c_str ();
            __httpRequestAndReplyBuffer__ += "Content-Length: ";
            __httpRequestAndReplyBuffer__ += httpReplyContent.length ();
            __httpRequestAndReplyBuffer__ += "\r\n\r\n";

            unsigned long httpReplyHeaderLen = __httpRequestAndReplyBuffer__.length ();

            // can not happen due to the difference in lengths, we can skip checking:
            // if (ths->__httpRequestAndReplyBuffer__.error ()) {
            //    dmesg ("[httpConn] __httpRequestAndReplyBuffer__ too small");
            //    sendAll (ths->__connectionSocket__, reply507, HTTP_CONNECTION_TIME_OUT);
            //    goto endOfConnection;
            // }

            unsigned long contentBytesToSendThisTime = min ((unsigned long) httpReplyContent.length (), HTTP_BUFFER_SIZE - httpReplyHeaderLen);
            unsigned long contentBytesSentTotal = 0;
            memcpy (&__httpRequestAndReplyBuffer__ [httpReplyHeaderLen], (char *) httpReplyContent.c_str (), contentBytesToSendThisTime);
            while (true) {
                if (__transport__->sendBlock (__httpRequestAndReplyBuffer__.c_str(), httpReplyHeaderLen + contentBytesToSendThisTime) <= 0)
                    return;

                httpReplyHeaderLen = 0; // we won't send the header any more
                contentBytesSentTotal += contentBytesToSendThisTime;
                contentBytesToSendThisTime = min (httpReplyContent.length () - contentBytesSentTotal, (unsigned long) HTTP_BUFFER_SIZE);
                if (!contentBytesToSendThisTime)
                    break;
                memcpy (__httpRequestAndReplyBuffer__.c_str(), (char *) httpReplyContent.c_str () + contentBytesSentTotal, contentBytesToSendThisTime);
            }

            // content-type provided with __httpRequestHandlerCallback__ was sent to the browser, continue with the next request on this connection
            goto nextHttpRequest;
        }

        // 4. try to process the request as a file name
        if (__replyWithFileContentPtr__)
            if ((this->*__replyWithFileContentPtr__) ())
                goto nextHttpRequest;

        // 5. HTTP request was not handeled above
        if (__transport__->sendString (reply404) <= 0)
            return;

    nextHttpRequest:
        // check how much stack did we use
        UBaseType_t highWaterMark = uxTaskGetStackHighWaterMark (NULL);
        if (__lastHighWaterMark__ > highWaterMark) {
            if (strcmp(__transport__->cipherName(), "None"))
                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "new HTTPS connection stack high water mark reached: " << highWaterMark << " B not used" );
            else
                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "new HTTP connection stack high water mark reached: " << highWaterMark << " B not used" );

            __lastHighWaterMark__ = highWaterMark;
        }

        // if we are running out of ESP32's resources we won't try to keep the connection alive, this would slow down the server a bit but it would let still it handle requests from different clients
        if (getSocket () >= LWIP_SOCKET_OFFSET + MEMP_NUM_NETCONN - 2)  // running out of sockets
            return;
        if (heap_caps_get_largest_free_block (MALLOC_CAP_INTERNAL) < HTTP_CONNECTION_STACK_SIZE) // there is not a memory block large enough evailable to start new tasks that would handle the new connection
            return;

        // restore the default values of member variables for the next HTTP request on this connection                              
        __httpRequestAndReplyBuffer__ = "";
        __httpReplyStatus__ = "200 OK";
        __httpReplyHeader__ = "";
    
    } while (keepAlive); // while

}




// ----- httpServer_t::httpConnection_t (inherits everything from webSocket_t, no extra implementation needed here) -----



// ----- httpServer_t implementation -----

tcpConnection_t *httpServer_t::__createConnectionInstance__ (int connectionSocket, char *clientIP, char *serverIP) {

    tcpConnection_t *tcpConnection;
    
    for (int i = 0; i < 5; i++) {
        tcpConnection = new (std::nothrow) tcpConnection_t (connectionSocket, clientIP, serverIP);
        if (tcpConnection) {
            break; // OK
        } else {
            if (i == 4) { // stop trying
                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "can't create connection instance, out of memory" );
                xSemaphoreTake (getLwIpMutex (), portMAX_DELAY);
                    send (connectionSocket, reply503, strlen (reply503), 0);
                    close (connectionSocket); // normally tcpConnection would do this but if it is not created we have to do it here since the connection was not created
                xSemaphoreGive (getLwIpMutex ());
                return NULL;
            }
            delay (50);
        }
    }

    if (tcpConnection->errNo ()) {
        lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "can't create connection instance, " << tcpConnection->errText () );
        delete tcpConnection;
        return NULL;
    }

    webSocket_t *httpConnection;
    for (int i = 0; i < 5; i++) {
        httpConnection = new (std::nothrow) webSocket_t (tcpConnection, __fileSystem__, __replyWithFileContentPtr__, __httpRequestHandlerCallback__, __wsRequestHandlerCallback__);
        if (httpConnection) {
            break; // OK
        } else {
            if (i == 4) { // stop trying
                lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "can't create HTTP connection instance, out of memory" );
                xSemaphoreTake (getLwIpMutex (), portMAX_DELAY);
                    send (connectionSocket, reply503, strlen (reply503), 0);
                xSemaphoreGive (getLwIpMutex ());
                delete (tcpConnection); // normally tcpConnection would do this but if it is not created we have to do it here since the connection was not created
                return NULL;
            }
            delay (50);
        }
    }

    tcpConnection->setIdleTimeout (HTTP_CONNECTION_TIME_OUT);    

    if (pdPASS != xTaskCreate ([] (void *thisInstance) {
                                                            httpConnection_t* ths = static_cast<httpConnection_t*>(thisInstance); // get "this" pointer

                                                            xSemaphoreTake (getLwIpMutex (), portMAX_DELAY);
                                                                __runningTcpConnections__ ++;
                                                            xSemaphoreGive (getLwIpMutex ());

                                                            ths->__runConnectionTask__ ();

                                                            xSemaphoreTake (getLwIpMutex (), portMAX_DELAY);
                                                                __runningTcpConnections__ --;
                                                            xSemaphoreGive (getLwIpMutex ());

                                                            delete static_cast<webSocket_t*>(ths);
                                                            vTaskDelete (NULL); // it is connection's responsibility to close itself
                                                        }
                                , "httpConn", HTTP_CONNECTION_STACK_SIZE, httpConnection, (tskIDLE_PRIORITY + 1), NULL)) {

        lstd::cout << ( dmesgQueue << "[httpServer.cpp," << __LINE__ << "] " "can't create connection task, running tasks: " << uxTaskGetNumberOfTasks () << ", max free block: " << heap_caps_get_largest_free_block (MALLOC_CAP_INTERNAL) << " B" );
        xSemaphoreTake (getLwIpMutex (), portMAX_DELAY);
            send (connectionSocket, reply503, strlen (reply503), 0);
        xSemaphoreGive (getLwIpMutex ());
        delete httpConnection; // (httpConnection will delete tcpConnection itself) normally tcpConnection would do this but if it is not running we have to do it here
        return NULL;
    }

    return NULL; // success, but don't return connection, since it may already been closed and destructed by now
}


