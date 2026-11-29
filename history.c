
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>

#include "history.h"
#include "file_lock.h"
#include "log.h"
#include <time.h>

/*
 * UNIX 기반 파일 충돌 방지 및 변경 이력 관리 시스템
 *
 * 파일명: history.c
 *
 * 주요 기능
 * 1. 파일 수정 전 자동 백업
 * 2. 파일 변경 이력 조회
 * 3. 선택한 이전 버전으로 파일 복구
 *
 * 변경 이력 조회 결과를 클라이언트에 전달할 수 있도록
 * 문자열 버퍼에 저장하는 방식으로 구현한다.
 */


/*
 * 백업 버전에 대한 작업 정보를 저장한다.
 * 예: data/history/file.txt.v5.meta
 *
 * 저장 정보:
 * 클라이언트 PID, 백업 시각, 작업 종류
 */
static int save_version_info(const char *backup_path,
                             pid_t client_pid,
                             const char *action) {
    char meta_path[600];

    int n = snprintf(meta_path, sizeof(meta_path),
                     "%s.meta", backup_path);

    if (n < 0 || (size_t)n >= sizeof(meta_path))
        return -1;

    // 메타데이터 파일 생성 (기존 파일 덮어쓰기 방지)
    int fd = open(meta_path, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd == -1)
        return -1;

    FILE *fp = fdopen(fd, "w");
    if (fp == NULL) {
        close(fd);
        unlink(meta_path);
        return -1;
    }

    time_t now = time(NULL);

    // 파일 이름과 작업 종류는 공백 없는 고정 문자열 사용
    if (fprintf(fp, "%ld %lld %s\n",
                (long)client_pid,
                (long long)now,
                action) < 0) {
        fclose(fp);
        unlink(meta_path);
        return -1;
    }

    if (fclose(fp) == EOF) {
        unlink(meta_path);
        return -1;
    }

    return 0;
}

/*
 * 함수명: backup_file
 *
 * 기능:
 * 파일 수정 전 현재 내용을 버전별로 백업한다.
 *
 * 주의:
 * 호출한 프로세스가 이미 파일 잠금을
 * 획득한 상태여야 한다.
 */
int backup_file(int fd, const char *filename,
                pid_t client_pid, const char *action){
    if (filename == NULL || filename[0] == '\0' ||
        strchr(filename, '/') != NULL) {
        fprintf(stderr, "잘못된 파일 이름\n");
        return -1;
    }

    // 백업 파일을 저장할 디렉터리 생성
    if (mkdir("data", 0755) == -1 && errno != EEXIST) {
        perror("data 디렉터리 생성 실패");
        return -1;
    }

    if (mkdir("data/history", 0755) == -1 &&
        errno != EEXIST) {
        perror("history 디렉터리 생성 실패");
        return -1;
    }

    char path[512];

    // 기존 버전과 겹치지 않는 번호 찾기
    for (int version = 1; version <= 9999; version++) {

        int len = snprintf(path, sizeof(path),
                           "data/history/%s.v%d",
                           filename, version);

        if (len < 0 || (size_t)len >= sizeof(path)) {
            fprintf(stderr, "백업 파일 경로가 너무 김\n");
            return -1;
        }

        // 기존 백업 파일은 덮어쓰지 않음
        int out = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);

        if (out == -1 && errno == EEXIST)
            continue;

        if (out == -1) {
            perror("백업 파일 생성 실패");
            return -1;
        }

        char buffer[4096];
        off_t offset = 0;

        // 현재 파일의 내용을 읽어 백업 파일에 저장
        while (1) {

            ssize_t n = pread(fd, buffer,
                              sizeof(buffer), offset);

            if (n == 0)
                break;

            if (n == -1) {
                if (errno == EINTR)
                    continue;

                perror("백업 읽기 실패");
                goto fail;
            }

            offset += n;

            ssize_t written = 0;

            while (written < n) {

                ssize_t w = write(out,
                                  buffer + written,
                                  (size_t)(n - written));

                if (w == -1 && errno == EINTR)
                    continue;

                if (w <= 0) {
                    fprintf(stderr, "백업 쓰기 실패\n");
                    goto fail;
                }

                written += w;
            }
        }

        if (close(out) == -1) {
            perror("백업 파일 닫기 실패");
            unlink(path);
            return -1;
        }
	

	// 백업 생성 요청자와 시각 저장
	if (save_version_info(path, client_pid, action) == -1) {
    		fprintf(stderr, "버전 정보 저장 실패\n");

    		// 메타데이터 저장 실패 시 이번 백업을 제거
    		unlink(path);
    		return -1;
	}

	printf("자동 백업 완료: %s\n", path);
		return 0;

        printf("자동 백업 완료: %s\n", path);
        return 0;

fail:
        close(out);
        unlink(path);
        return -1;
    }

    fprintf(stderr, "백업 버전 수 초과\n");
    return -1;
}



/*
 * 변경 이력 조회
 *
 * 버전 번호, 파일 크기, 요청 클라이언트 PID,
 * 백업 시각, 작업 종류를 조회한다.
 *
 * 기존 백업에 메타데이터가 없으면
 * 작업자 정보 없음으로 표시한다.
 */
int list_history(const char *filename,
                 char *buffer, size_t size) {

    if (filename == NULL || buffer == NULL || size == 0 ||
        filename[0] == '\0' || strchr(filename, '/') != NULL)
        return -1;

    buffer[0] = '\0';

    size_t used = 0;
    int count = 0;

    for (int version = 1; version <= 9999; version++) {
        char path[512];
        char meta_path[600];

        int n = snprintf(path, sizeof(path),
                         "data/history/%s.v%d",
                         filename, version);

        if (n < 0 || (size_t)n >= sizeof(path))
            return -1;

        struct stat info;

        if (stat(path, &info) != 0 || !S_ISREG(info.st_mode))
            continue;

        count++;

        n = snprintf(meta_path, sizeof(meta_path),
                     "%s.meta", path);

        if (n < 0 || (size_t)n >= sizeof(meta_path))
            return -1;

        long pid = 0;
        long long timestamp = 0;
        char action[32] = {0};

        FILE *fp = fopen(meta_path, "r");

        int has_meta = 0;

        if (fp != NULL) {
            if (fscanf(fp, "%ld %lld %31s",
                       &pid, &timestamp, action) == 3) {
                has_meta = 1;
            }
            fclose(fp);
        }

        char entry[256];

        if (has_meta) {
            time_t t = (time_t)timestamp;
            struct tm tm_info;
            char date[32] = "시간 확인 불가";

            if (localtime_r(&t, &tm_info) != NULL) {
                strftime(date, sizeof(date),
                         "%Y-%m-%d %H:%M:%S", &tm_info);
            }

            const char *work =
                strcmp(action, "RESTORE") == 0
                ? "파일 복구" : "파일 수정";

            snprintf(entry, sizeof(entry),
                     "버전 %d | %lld bytes\n"
                     "  작업: %s\n"
                     "  요청 PID: %ld\n"
                     "  백업 시각: %s\n\n",
                     version,
                     (long long)info.st_size,
                     work, pid, date);
        } else {
            snprintf(entry, sizeof(entry),
                     "버전 %d | %lld bytes\n"
                     "  요청자 정보 없음 (기존 백업)\n\n",
                     version, (long long)info.st_size);
        }

        size_t len = strlen(entry);

        // 응답 버퍼가 가득 차면 더 이상 추가하지 않음
        if (len >= size - used) {
            const char *notice = "... 추가 이력 생략\n";
            size_t remain = size - used;

            if (remain > 1) {
                snprintf(buffer + used, remain,
                         "%s", notice);
            }
            break;
        }

        memcpy(buffer + used, entry, len + 1);
        used += len;
    }

    if (count == 0) {
        snprintf(buffer, size,
                 "저장된 변경 이력이 없습니다.");
    }

    return count;
}



/*
 * 함수명: restore_file
 *
 * 기능:
 * 사용자가 선택한 이전 버전으로 파일을 복구한다.
 *
 * 처리 순서:
 * 1. 복구할 백업 파일 열기
 * 2. 현재 파일 열기
 * 3. 파일 잠금 획득
 * 4. 현재 내용 자동 백업
 * 5. 선택한 버전으로 복구
 * 6. 잠금 해제
 * 7. 작업 로그 기록
 */
int restore_file(const char *filename, int version,
                 pid_t client_pid){

    if (filename == NULL || filename[0] == '\0' ||
        strchr(filename, '/') != NULL ||
        version < 1 || version > 9999) {
        fprintf(stderr, "잘못된 파일명 또는 버전\n");
        return -1;
    }

    char path[512];

    int len = snprintf(path, sizeof(path),
                       "data/history/%s.v%d",
                       filename, version);

    if (len < 0 || (size_t)len >= sizeof(path))
        return -1;

    // 복구할 백업 파일 열기
    int src = open(path, O_RDONLY);

    if (src == -1) {
        perror("백업 파일 열기 실패");
        return -1;
    }

    // 현재 파일 열기
    int fd = open(filename, O_RDWR);

    if (fd == -1) {
        perror("원본 파일 열기 실패");
        close(src);
        return -1;
    }

    // 다른 프로세스가 동시에 수정하지 못하도록 잠금
    if (lock_file(fd) == -1) {
        close(fd);
        close(src);
        return -1;
    }

    int result = -1;

    // 복구 전 현재 내용도 백업
    if (backup_file(fd, filename, client_pid, "RESTORE") == -1)
        goto cleanup;

    // 기존 파일 내용 삭제
    if (ftruncate(fd, 0) == -1) {
        perror("파일 초기화 실패");
        goto cleanup;
    }

    // 파일 쓰기 위치를 처음으로 이동
    if (lseek(fd, 0, SEEK_SET) == -1) {
        perror("파일 위치 이동 실패");
        goto cleanup;
    }

    char buffer[4096];

    // 이전 버전의 내용을 현재 파일에 복사
    while (1) {

        ssize_t n = read(src, buffer, sizeof(buffer));

        if (n == 0)
            break;

        if (n == -1) {
            if (errno == EINTR)
                continue;

            perror("백업 읽기 실패");
            goto cleanup;
        }

        ssize_t total = 0;

        while (total < n) {

            ssize_t w = write(fd, buffer + total,
                              (size_t)(n - total));

            if (w == -1 && errno == EINTR)
                continue;

            if (w <= 0) {
                perror("복구 쓰기 실패");
                goto cleanup;
            }

            total += w;
        }
    }

    printf("버전 %d 복구 완료!\n", version);
    result = 0;

cleanup:

    // 파일 잠금 해제
    if (unlock_file(fd) == -1)
        result = -1;

    if (close(fd) == -1) {
        perror("파일 닫기 실패");
        result = -1;
    }

    close(src);

    // 복구 성공 시 작업 로그 기록
    if (result == 0) {
        if (log_action("RESTORE", filename, version) == -1) {
            fprintf(stderr,
                    "복구는 완료되었으나 로그 기록 실패\n");
        }
    }

    return result;
}

