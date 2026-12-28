// SPDX-License-Identifier: MIT
/* wmtup - bring up the MT6582 WiFi/BT/GPS/FM block (CONSYS) without Android.
 *
 * Replaces wmt_loader and 6620_launcher on vendor 3.4 kernels that have the
 * drivers built in. Keep it running: the chip asks for its patches again each
 * time it is powered on.
 *
 *   wmtup [firmware-dir]          default: /etc/firmware
 *   echo 1 > /dev/wmtWifi         then wlan0 appears; 0 turns it off
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

/* /dev/wmtdetect */
#define DETECT_SET_CHIP     0x40047701
#define DETECT_GET_SOC_CHIP 0x80047703
#define DETECT_MODULE_INIT  0x80047704
#define DETECT_RELEASE      0x80047705
/* /dev/stpwmt */
#define WMT_SET_PATCH_NAME  0x4004a004
#define WMT_SET_STP_MODE    0x4004a005
#define WMT_GET_CHIP_INFO   0x8004a00c   /* arg 2: firmware version */
#define WMT_LAUNCHER_KILL   0x4004a00d
#define WMT_SET_PATCH_NUM   0x4004a00e
#define WMT_SET_PATCH_INFO  0x4004a00f
#define STP_BTIF_FM_I2S     0x23

struct patch_info { int seq; unsigned char addr[4]; char name[256]; };

static const char *fwdir = "/etc/firmware";

/* major number of a character device, 0 if the driver is not registered */
static int chr_major(const char *name)
{
	char line[128], n[64];
	int mj, found = 0;
	FILE *f = fopen("/proc/devices", "r");

	while (f && fgets(line, sizeof line, f) && strncmp(line, "Block", 5))
		if (sscanf(line, "%d %63s", &mj, n) == 2 && !strcmp(n, name))
			found = mj;
	if (f)
		fclose(f);
	return found;
}

static void make_node(const char *dev, const char *driver)
{
	int mj = chr_major(driver);

	if (!mj || !access(dev, F_OK))
		return;
	if (mknod(dev, S_IFCHR | 0600, makedev(mj, 0)))
		perror(dev);
}

/* Patch header: 0x16 firmware version (big endian), 0x18 count<<4 | sequence,
 * 0x19..0x1b load address. */
static int send_patches(int fd)
{
	int ver = ioctl(fd, WMT_GET_CHIP_INFO, 2), sent = 0;
	struct dirent *e;
	DIR *d = opendir(fwdir);

	if (!d) {
		perror(fwdir);
		return -1;
	}
	while ((e = readdir(d))) {
		struct patch_info p = { 0 };
		unsigned char h[28];
		int f, n;

		if (!strstr(e->d_name, "_patch_") || !strstr(e->d_name, "_hdr.bin"))
			continue;
		if (snprintf(p.name, sizeof p.name, "%s/%s", fwdir, e->d_name) >= (int)sizeof p.name)
			continue;
		f = open(p.name, O_RDONLY);
		n = f < 0 ? -1 : read(f, h, sizeof h);
		if (f >= 0)
			close(f);
		if (n != sizeof h || (h[0x16] << 8 | h[0x17]) != (ver & 0xffff))
			continue;
		if (!sent && ioctl(fd, WMT_SET_PATCH_NUM, h[0x18] >> 4))
			perror("set patch count");
		p.seq = h[0x18] & 15;
		memcpy(p.addr, h + 0x18, 4);
		p.addr[0] = 0;
		if (ioctl(fd, WMT_SET_PATCH_INFO, &p))
			perror(p.name);
		else
			sent++;
		printf("patch %d of %d: %s\n", p.seq, h[0x18] >> 4, p.name);
	}
	closedir(d);
	if (!sent)
		printf("no patch for firmware version 0x%04x in %s\n", ver, fwdir);
	return sent ? 0 : -1;
}

int main(int argc, char **argv)
{
	static char empty[256];
	int fd;

	if (argc > 1)
		fwdir = argv[1];
	setvbuf(stdout, NULL, _IOLBF, 0);
	signal(SIGPIPE, SIG_IGN);

	if (!chr_major("mtk_stp_wmt")) {	/* drivers must be started once per boot */
		int id;

		fd = open("/dev/wmtdetect", O_RDWR | O_NOCTTY);
		if (fd < 0) {
			perror("/dev/wmtdetect");
			return 1;
		}
		id = ioctl(fd, DETECT_GET_SOC_CHIP, 0);
		printf("chip 0x%x\n", id);
		if (id <= 0)
			return 1;
		ioctl(fd, DETECT_SET_CHIP, id);
		ioctl(fd, DETECT_RELEASE, id);
		if (ioctl(fd, DETECT_MODULE_INIT, id)) {
			perror("driver init");
			return 1;
		}
		close(fd);
		sleep(1);
	}
	make_node("/dev/stpwmt", "mtk_stp_wmt");
	make_node("/dev/wmtWifi", "mtk_wmt_WIFI_chrdev");

	fd = open("/dev/stpwmt", O_RDWR | O_NOCTTY);
	if (fd < 0) {
		perror("/dev/stpwmt");
		return 1;
	}
	ioctl(fd, WMT_SET_PATCH_NAME, empty);
	ioctl(fd, WMT_SET_STP_MODE, STP_BTIF_FM_I2S);
	ioctl(fd, WMT_LAUNCHER_KILL, 0);
	puts("ready");

	for (;;) {
		struct pollfd p = { .fd = fd, .events = POLLIN | POLLRDNORM };
		char cmd[256] = { 0 };
		const char *reply = "cmd not found";
		int r = poll(&p, 1, 2000);

		if (r < 0 && errno != EINTR) {
			perror("poll");
			return 1;
		}
		if (r <= 0 || !(p.revents & POLLIN) || read(fd, cmd, sizeof cmd - 1) <= 0)
			continue;
		if (!strcmp(cmd, "srh_patch"))
			reply = send_patches(fd) ? "resp_-1" : "ok";
		printf("%s -> %s\n", cmd, reply);
		if (write(fd, reply, strlen(reply)) < 0)
			perror("reply");
	}
}
