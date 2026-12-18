/*
    thread_safe_circular_buffer.h
 
    This file is part of Multitasking HTTP, FTP, Telnet, NTP, SMTP servers and clients for ESP32 - Arduino library: https://github.com/BojanJurca/Multitasking-Http-Ftp-Telnet-Ntp-Smtp-Servers-and-clients-for-ESP32-Arduino-Library

 
    Nov 23, 2026, Bojan Jurca

*/


#include <circular_buffer.h>        // include LightweightSTL library: https://github.com/BojanJurca/Lightweight-Standard-Template-Library-STL-for-Arduino


#ifndef __THREAD_SAFE_CIRCULAR_BUFFER_H__
    #define __THREAD_SAFE_CIRCULAR_BUFFER_H__


    template<class T, size_t maxSize> class thread_safe_circular_buffer : public lstd::circular_buffer<T> {

        public:

            thread_safe_circular_buffer() : lstd::circular_buffer<T>(maxSize) {}

            void Lock() { xSemaphoreTakeRecursive(__mutex__, portMAX_DELAY); } 

            void Unlock() { xSemaphoreGiveRecursive(__mutex__); }

            void push_back(T element) {
                Lock();
                if (lstd::circular_buffer<T>::size() >= maxSize) {
                    popped_front(lstd::circular_buffer<T>::front());
                    lstd::circular_buffer<T>::pop_front();
                }
                pushed_back(element);
                lstd::circular_buffer<T>::push_back(element);
                Unlock();
            }

            void pop_front() {
                Lock();
                lstd::circular_buffer<T>::pop_front();
                Unlock();
            }

            virtual void pushed_back(T& element) {}
            virtual void popped_front(T& element) {}

            class iterator : public lstd::circular_buffer<T>::iterator {
              
                public:

                    iterator(thread_safe_circular_buffer* cq, size_t position) : lstd::circular_buffer<T>::iterator(cq, position) { __cq__ = cq; }

                    ~iterator() { __cq__->Unlock(); }

                private:

                    thread_safe_circular_buffer *__cq__;

            };

            iterator begin() { 
                Lock(); 
                return iterator(this, 0); 
            } 
            
            iterator end() { 
                Lock(); 
                return iterator(this, lstd::circular_buffer<T>::size()); 
            } 


        private:
            
            StaticSemaphore_t __mutexBuffer__;
            SemaphoreHandle_t __mutex__ = xSemaphoreCreateRecursiveMutexStatic(&__mutexBuffer__); 

    };


#endif
