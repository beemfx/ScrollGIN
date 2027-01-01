// (c) Beem Media. All rights reserved.

#include "img_private.h"

#include <stdlib.h>
#include <string.h>

typedef struct img_file{
	img_dword nSize;
	img_dword nPointer;
	img_void* pData;
}img_file;

img_void* img_file_open(img_void* pData, img_dword nSize)
{
	img_file* pFile=(img_file*)img_malloc(sizeof(img_file));
	if(!pFile)
		return NULL;

	memset(pFile, 0, sizeof(img_file));
	pFile->nSize=nSize;
	pFile->pData=pData;
	pFile->nPointer=0;
	return pFile;
}
img_int img_file_close(img_void* stream)
{
	img_file* pFile=(img_file*)stream;
	// It isn't necessary to free pFile->pData.
	// because that data should be freed elsewhere.
	if(pFile)img_free(pFile);
	return 0;
}

img_int img_file_seek(img_void* stream, img_long offset, IMGSEEK origin)
{
	img_file* pFile=(img_file*)stream;
	img_dword nBase=0, nDistance=0;
	if(!pFile)
		return 0;
	switch(origin)
	{
	case IMG_SEEK_SET:
		nBase=0;
		break;
	case IMG_SEEK_CUR:
		nBase=pFile->nPointer;
		break;
	case IMG_SEEK_END:
		nBase=pFile->nSize;
		break;
	default:
		return pFile->nPointer;
	}

	// Stop at the start or end of the data. The position is unsigned, so
	// check before moving.
	if(offset<0)
	{
		nDistance=(img_dword)(-(offset+1))+1;
		pFile->nPointer=nDistance>nBase?0:nBase-nDistance;
	}
	else
	{
		nDistance=(img_dword)offset;
		pFile->nPointer=nDistance>pFile->nSize-nBase?pFile->nSize:nBase+nDistance;
	}
	return pFile->nPointer;
}

img_long img_file_tell(img_void* stream)
{
	img_file* pFile=(img_file*)stream;
	if(!pFile)
		return 0;
	return pFile->nPointer;
}

img_uint img_file_read(img_void* buffer, img_uint size, img_uint count, img_void* stream)
{
	img_dword nBytesToRead=0;

	img_file* pFile=(img_file*)stream;
	if(!pFile)
		return 0;

	// Read no further than the end. Checked by division, since count*size
	// could overflow.
	nBytesToRead=pFile->nSize-pFile->nPointer;
	if(size && count<=nBytesToRead/size)
		nBytesToRead=(img_dword)count*size;
	else if(!size)
		nBytesToRead=0;

	memcpy(buffer, (void*)((img_byte*)pFile->pData+pFile->nPointer), nBytesToRead);

	pFile->nPointer+=nBytesToRead;
	return nBytesToRead;
}
