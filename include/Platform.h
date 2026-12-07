#pragma once

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #include <bcrypt.h>
  #pragma comment(lib, "ws2_32.lib")
  #pragma comment(lib, "bcrypt.lib")
  using socket_t = SOCKET;
  #define CLOSE_SOCKET closesocket
  #define INVALID_SOCKET_VALUE INVALID_SOCKET
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  using socket_t = int;
  #define CLOSE_SOCKET close
  #define INVALID_SOCKET_VALUE (-1)
#endif

