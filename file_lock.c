#include <stdio.h>
#include <fcntl.h>
#include <errno.h>
#include "file_lock.h"
#include <unistd.h>

// 파일 전체에 쓰기 잠금 설정
int lock_file(int fd) {
    struct flock lock = {0};

    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;

    // 먼저 잠금 획득 시도
    if (fcntl(fd, F_SETLK, &lock) == 0) {
        return 0;
    }

    if (errno != EACCES && errno != EAGAIN) {
        perror("파일 잠금 실패");
        return -1;
    }

    printf("다른 프로세스가 사용 중입니다. 대기합니다.\n");
    fflush(stdout);

    // 다른 프로세스가 잠금을 해제할 때까지 대기
    while (fcntl(fd, F_SETLKW, &lock) == -1) {
        if (errno == EINTR) continue;

        perror("파일 잠금 대기 실패");
        return -1;
    }

    return 0;
}

// 파일 잠금 해제
int unlock_file(int fd) {
    struct flock lock = {0};

    lock.l_type = F_UNLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;

    if (fcntl(fd, F_SETLK, &lock) == -1) {
        perror("파일 잠금 해제 실패");
        return -1;
    }

    return 0;
}


/*
 * 함수명: check_file_lock
 *
 * 기능:
 * 다른 프로세스가 파일에 쓰기 잠금을 설정했는지 확인한다.
 *
 * F_GETLK를 사용하여 잠금 상태만 조회하며,
 * 실제 잠금을 획득하거나 해제하지 않는다.
 *
 * 반환값:
 *  1 : 다른 프로세스가 파일을 잠금
 *  0 : 충돌하는 잠금 없음
 * -1 : 오류 발생
 *
 * holder_pid:
 * 잠금을 보유한 프로세스의 PID 저장
 */
int check_file_lock(const char *filename, pid_t *holder_pid) {

    if (filename == NULL || holder_pid == NULL)
        return -1;

    // 파일을 읽기/쓰기 모드로 열기
    int fd = open(filename, O_RDWR);

    if (fd == -1) {
        perror("파일 열기 실패");
        return -1;
    }

    struct flock lock = {0};

    // 파일 전체에 쓰기 잠금을 요청한다고 가정하여 검사
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;

    // 현재 잠금 상태 확인
    if (fcntl(fd, F_GETLK, &lock) == -1) {
        perror("파일 잠금 상태 조회 실패");
        close(fd);
        return -1;
    }

    int result;

    if (lock.l_type == F_UNLCK) {
        // 충돌하는 잠금이 없는 상태
        *holder_pid = 0;
        result = 0;
    } else {
        // 다른 프로세스가 잠금 중인 상태
        *holder_pid = lock.l_pid;
        result = 1;
    }

    close(fd);

    return result;
}

