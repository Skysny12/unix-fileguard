
#ifndef FILE_LOCK_H
#define FILE_LOCK_H

#include <sys/types.h>

// 파일 잠금 획득
int lock_file(int fd);

// 파일 잠금 해제
int unlock_file(int fd);

// 파일 잠금 상태 조회
// 1: 잠금 중, 0: 잠금 없음, -1: 오류
int check_file_lock(const char *filename, pid_t *holder_pid);

#endif

