/* SPDX-License-Identifier: MIT */
/*
 * ebasic - system interface of the Unix port.
 *
 * With a regular libc this only includes the usual headers. With nolibc
 * (which defines NOLIBC and is force-included by the build), the missing
 * functions are implemented here with raw system calls: sockets (for
 * LISTEN and HTTP), termios (including the line speed), sigaction
 * (SIG_IGN/SIG_DFL only) and rename.
 */
#ifndef PORT_UNIX_COMPAT_H
#define PORT_UNIX_COMPAT_H

#ifndef NOLIBC
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <dirent.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>

#ifndef NOLIBC

#include <termios.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>

static inline int sig_set(int sig, void (*handler)(int))
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler;
	return sigaction(sig, &sa, NULL);
}

/* directory iteration */
struct dir_it {
	DIR *d;
};

static inline struct dir_it *dir_open(const char *path)
{
	struct dir_it *it = malloc(sizeof(*it));

	if (it && !(it->d = opendir(path))) {
		free(it);
		it = NULL;
	}
	return it;
}

static inline const char *dir_next(struct dir_it *it)
{
	struct dirent *de = readdir(it->d);

	return de ? de->d_name : NULL;
}

static inline void dir_close(struct dir_it *it)
{
	closedir(it->d);
	free(it);
}

#else /* NOLIBC */

#include <linux/in.h>
#include <linux/termios.h>
#include <asm/socket.h>

#define AF_INET       2
#if defined(__mips__)
#define SOCK_STREAM   2
#else
#define SOCK_STREAM   1
#endif
#define MSG_NOSIGNAL  0x4000
#define TCSANOW       0
#define TCSADRAIN     1
#define TCSAFLUSH     2

typedef unsigned int socklen_t;

#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
static inline uint16_t htons(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }
static inline uint32_t htonl(uint32_t v) { return __builtin_bswap32(v); }
#else
static inline uint16_t htons(uint16_t v) { return v; }
static inline uint32_t htonl(uint32_t v) { return v; }
#endif
#define ntohs htons
#define ntohl htonl

static inline int socket(int domain, int type, int proto)
{
	return __sysret(my_syscall3(__NR_socket, domain, type, proto));
}

static inline int bind(int fd, const void *sa, socklen_t len)
{
	return __sysret(my_syscall3(__NR_bind, fd, sa, len));
}

static inline int listen(int fd, int backlog)
{
	return __sysret(my_syscall2(__NR_listen, fd, backlog));
}

static inline int connect(int fd, const void *sa, socklen_t len)
{
	return __sysret(my_syscall3(__NR_connect, fd, sa, len));
}

static inline int accept(int fd, void *sa, socklen_t *len)
{
	return __sysret(my_syscall4(__NR_accept4, fd, sa, len, 0));
}

static inline int setsockopt(int fd, int level, int opt, const void *val, socklen_t len)
{
	return __sysret(my_syscall5(__NR_setsockopt, fd, level, opt, val, len));
}

static inline ssize_t send(int fd, const void *buf, size_t len, int flags)
{
	return __sysret(my_syscall6(__NR_sendto, fd, buf, len, flags, NULL, 0));
}

static inline int tcgetattr(int fd, struct termios *t)
{
	return ioctl(fd, TCGETS, t);
}

static inline int tcsetattr(int fd, int action, const struct termios *t)
{
	return ioctl(fd, action == TCSANOW ? TCSETS : action == TCSADRAIN ? TCSETSW : TCSETSF, t);
}

/* the kernel's termios keeps the speed in c_cflag (input speed = output) */
typedef unsigned int speed_t;

static inline speed_t cfgetospeed(const struct termios *t)
{
	return t->c_cflag & CBAUD;
}

static inline int cfsetospeed(struct termios *t, speed_t s)
{
	t->c_cflag = (t->c_cflag & ~(CBAUD | CIBAUD)) | (s & CBAUD);
	return 0;
}

static inline int cfsetispeed(struct termios *t, speed_t s)
{
	(void)t; (void)s;
	return 0;
}

static inline int isatty(int fd)
{
	struct termios t;

	return ioctl(fd, TCGETS, &t) == 0;
}

static inline int rename(const char *from, const char *to)
{
#ifdef __NR_renameat2
	return __sysret(my_syscall5(__NR_renameat2, AT_FDCWD, from, AT_FDCWD, to, 0));
#elif defined(__NR_renameat)
	return __sysret(my_syscall4(__NR_renameat, AT_FDCWD, from, AT_FDCWD, to));
#else
	return __sysret(my_syscall2(__NR_rename, from, to));
#endif
}

/* only SIG_IGN and SIG_DFL are needed, so no signal restorer is required */
static inline int sig_set(int sig, void (*handler)(int))
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler;
	return __sysret(my_syscall4(__NR_rt_sigaction, sig, &sa, NULL, sizeof(sa.sa_mask)));
}

/* directory iteration with getdents64(), several entries per call. Note:
 * nolibc's readdir_r() is not used as it truncates 64-bit directory
 * offsets (e.g. ext4 hashes) and then stops after the first entry.
 */
struct dir_it {
	int fd, len, pos;
	char buf[2048] __attribute__((aligned(8)));
};

static inline struct dir_it *dir_open(const char *path)
{
	struct dir_it *it = malloc(sizeof(*it));

	if (!it)
		return NULL;
	it->fd = open(path, O_RDONLY | O_DIRECTORY);
	if (it->fd < 0) {
		free(it);
		return NULL;
	}
	it->len = it->pos = 0;
	return it;
}

static inline const char *dir_next(struct dir_it *it)
{
	struct linux_dirent64 *de;

	if (it->pos >= it->len) {
		it->len = sys_getdents64(it->fd, (void *)it->buf, sizeof(it->buf));
		it->pos = 0;
		if (it->len <= 0)
			return NULL;
	}
	de = (void *)(it->buf + it->pos);
	it->pos += de->d_reclen;
	return de->d_name;
}

static inline void dir_close(struct dir_it *it)
{
	close(it->fd);
	free(it);
}

#endif /* NOLIBC */

#endif
