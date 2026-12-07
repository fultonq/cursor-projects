#include "platform.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

struct tm *shop_localtime(const time_t *t, struct tm *out)
{
    if (!t || !out) {
        return NULL;
    }
#if defined(_WIN32) && !defined(__CYGWIN__)
    return localtime_s(out, t) == 0 ? out : NULL;
#else
    return localtime_r(t, out);
#endif
}

bool shop_file_lock_exclusive(int fd)
{
    if (fd < 0) {
        return false;
    }
    struct flock fl;
    memset(&fl, 0, sizeof(fl));
    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = 0;
    fl.l_len = 0; /* whole file */
    for (;;) {
        if (fcntl(fd, F_SETLK, &fl) == 0) {
            return true;
        }
        if (errno == EINTR) {
            continue;
        }
        return false;
    }
}

void shop_file_unlock(int fd)
{
    if (fd < 0) {
        return;
    }
    struct flock fl;
    memset(&fl, 0, sizeof(fl));
    fl.l_type = F_UNLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = 0;
    fl.l_len = 0;
    (void)fcntl(fd, F_SETLK, &fl);
}
