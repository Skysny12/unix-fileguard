
# UNIX FileGuard 프로젝트 Makefile

# 컴파일러 및 컴파일 옵션
CC = gcc
CFLAGS = -Wall -Wextra -std=gnu11

# 서버와 클라이언트 실행 파일
TARGETS = server client

# 서버에서 사용하는 오브젝트 파일
SERVER_OBJS = server.o ipc.o file_manager.o file_lock.o history.o log.o

# 클라이언트에서 사용하는 오브젝트 파일
CLIENT_OBJS = client.o ipc.o

# 기본 빌드
all: $(TARGETS)

# 서버 실행 파일 생성
server: $(SERVER_OBJS)
	$(CC) $(CFLAGS) -o $@ $^

# 클라이언트 실행 파일 생성
client: $(CLIENT_OBJS)
	$(CC) $(CFLAGS) -o $@ $^

# .c 파일을 .o 파일로 컴파일
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# 헤더 파일 의존성
server.o: server.c common.h ipc.h file_manager.h history.h file_lock.h
client.o: client.c common.h ipc.h
ipc.o: ipc.c ipc.h common.h
file_manager.o: file_manager.c file_manager.h file_lock.h history.h log.h
file_lock.o: file_lock.c file_lock.h
history.o: history.c history.h file_lock.h log.h
log.o: log.c log.h

# 컴파일 결과 삭제
clean:
	rm -f *.o $(TARGETS)

# 전체 재컴파일
rebuild: clean all

.PHONY: all clean rebuild

