//
// diskio_host.cpp
//
// FatFs disk access for the Android build (HOST_SD=fatfs, HostCore.cmake):
// volume "SD:" is a disk image file (a copy of the MDT SD card, partitioned
// or not), set with host_sd_image() before the sketch mounts it. The Linux
// build's card is a directory (sd_posix.cpp).
//
#include <fatfs/ff.h>
#include <fatfs/diskio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string>

static const unsigned SectorSize = FF_MIN_SS;

static std::string s_ImagePath;
static int s_hImage = -1;
static DWORD s_nSectors = 0;

void host_sd_image (const char *pPath)
{
	s_ImagePath = pPath ? pPath : "";
}

extern "C" DSTATUS disk_status (BYTE pdrv)
{
	return pdrv == 0 && s_hImage >= 0 ? 0 : STA_NOINIT;
}

extern "C" DSTATUS disk_initialize (BYTE pdrv)
{
	if (pdrv != 0 || s_ImagePath.empty ())
	{
		return STA_NOINIT | STA_NODISK;
	}

	if (s_hImage < 0)
	{
		s_hImage = open (s_ImagePath.c_str (), O_RDWR);
		if (s_hImage < 0)
		{
			return STA_NOINIT | STA_NODISK;
		}

		struct stat Stat;
		fstat (s_hImage, &Stat);
		s_nSectors = Stat.st_size / SectorSize;
	}

	return 0;
}

extern "C" DRESULT disk_read (BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	if (disk_status (pdrv))
	{
		return RES_NOTRDY;
	}

	ssize_t nBytes = (ssize_t) count * SectorSize;

	return pread (s_hImage, buff, nBytes, (off_t) sector * SectorSize) == nBytes ? RES_OK : RES_ERROR;
}

extern "C" DRESULT disk_write (BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
	if (disk_status (pdrv))
	{
		return RES_NOTRDY;
	}

	ssize_t nBytes = (ssize_t) count * SectorSize;

	return pwrite (s_hImage, buff, nBytes, (off_t) sector * SectorSize) == nBytes ? RES_OK : RES_ERROR;
}

extern "C" DRESULT disk_ioctl (BYTE pdrv, BYTE cmd, void *buff)
{
	if (disk_status (pdrv))
	{
		return RES_NOTRDY;
	}

	switch (cmd)
	{
	case CTRL_SYNC:
		return fsync (s_hImage) == 0 ? RES_OK : RES_ERROR;

	case GET_SECTOR_COUNT:
		*(LBA_t *) buff = s_nSectors;
		return RES_OK;

	case GET_SECTOR_SIZE:
		*(WORD *) buff = SectorSize;
		return RES_OK;

	case GET_BLOCK_SIZE:
		*(DWORD *) buff = 1;
		return RES_OK;

	default:
		return RES_PARERR;
	}
}
