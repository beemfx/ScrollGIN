// (c) Beem Media. All rights reserved.

#include "img_private.h"

#include <string.h>

// Sizes of the parts of a file.
#define BMP_FILE_HEADER_SIZE 14
#define BMP_INFO_HEADER_SIZE 40
#define BMP_V5_HEADER_SIZE   124

// Values of the compression field.
#define BMP_RGB            0
#define BMP_RLE8           1
#define BMP_RLE4           2
#define BMP_BITFIELDS      3
#define BMP_ALPHABITFIELDS 6

// The things we need to know about a file, taken from its headers.
typedef struct bmp_info_s
{
	img_dword nWidth;
	img_dword nHeight;
	img_bool  bTopDown;
	img_word  nBitCount;
	img_dword nCompression;
	img_dword nDataOffset;    // Where the pixel data starts.
	img_dword nPaletteOffset; // Where the palette starts.
	img_dword nFileColors;    // Palette entries stored in the file.
	img_dword nMask[4];       // Red, green, blue and alpha.
	img_dword nRowBytes;      // Bytes of pixels in an uncompressed row.
	img_dword nStride;        // The same, with the padding.
}bmp_info_s;

// Function prototypes for bitmap files.
static img_bool BMP_ReadHeaders(img_void* stream, IMG_CALLBACKS* lpCB, bmp_info_s* pInfo);
static img_bool BMP_ReadPalette(img_void* stream, IMG_CALLBACKS* lpCB, const bmp_info_s* pInfo, IMG* lpImage);
static img_bool BMP_ReadRows(img_void* stream, IMG_CALLBACKS* lpCB, const bmp_info_s* pInfo, IMG* lpImage);
static img_bool BMP_DecodeRLE(img_void* stream, IMG_CALLBACKS* lpCB, const bmp_info_s* pInfo, IMG* lpImage);

// Values in the file are little endian.
static img_dword BMP_Word(const img_byte* p)
{
	return (img_dword)p[0]|((img_dword)p[1]<<8);
}

static img_dword BMP_DWord(const img_byte* p)
{
	return BMP_Word(p)|(BMP_Word(p+2)<<16);
}

static img_bool BMP_Read(img_void* stream, IMG_CALLBACKS* lpCB, img_void* pBuffer, img_dword nSize)
{
	return lpCB->read(pBuffer, 1, nSize, stream)==nSize;
}

// The loading function.
IMG* IMG_LoadBMPCallbacks(img_void* stream, IMG_CALLBACKS* lpCB)
{
	IMG* lpImage=NULL;
	bmp_info_s Info;
	img_dword nBytesPerPixel=0;
	img_bool bRead=IMG_FALSE;

	// Supports 1, 4, 8, 16, 24 and 32 bit images, RLE4 and RLE8 compression,
	// color masks, and bottom-up or top-down rows, with a Windows info header of
	// any version. OS/2 headers and 2 bit images are not supported.
	//
	// Images with a bit depth less than 8 are converted to 8 bit. 16 bit images
	// stay 16 bit if they are 5-5-5 or 5-6-5. Other 16 and 32 bit images are
	// converted to 32 bit if they have an alpha mask, and to 24 bit if not.

	memset(&Info, 0, sizeof(bmp_info_s));
	if(!BMP_ReadHeaders(stream, lpCB, &Info))
		return NULL;

	lpImage=(IMG*)img_malloc(sizeof(IMG));
	if(!lpImage)
		return NULL;

	memset(lpImage, 0, sizeof(IMG));
	lpImage->nWidth=(img_word)Info.nWidth;
	lpImage->nHeight=(img_word)Info.nHeight;
	lpImage->nOrient=Info.bTopDown?IMGORIENT_TOPLEFT:IMGORIENT_BOTTOMLEFT;
	lpImage->nPaletteFmt=IMGFMT_NONE;

	if(Info.nBitCount<=8)
	{
		lpImage->nBitDepth=8;
		lpImage->nDataFmt=IMGFMT_PALETTE;
	}
	else if(Info.nBitCount==24)
	{
		lpImage->nBitDepth=24;
		lpImage->nDataFmt=IMGFMT_R8G8B8;
	}
	else if(Info.nBitCount==16 && !Info.nMask[3] &&
		Info.nMask[0]==0x7C00 && Info.nMask[1]==0x03E0 && Info.nMask[2]==0x001F)
	{
		lpImage->nBitDepth=16;
		lpImage->nDataFmt=IMGFMT_X1R5G5B5;
	}
	else if(Info.nBitCount==16 && !Info.nMask[3] &&
		Info.nMask[0]==0xF800 && Info.nMask[1]==0x07E0 && Info.nMask[2]==0x001F)
	{
		lpImage->nBitDepth=16;
		lpImage->nDataFmt=IMGFMT_R5G6B5;
	}
	else
	{
		lpImage->nBitDepth=Info.nMask[3]?32:24;
		lpImage->nDataFmt=Info.nMask[3]?IMGFMT_A8R8G8B8:IMGFMT_R8G8B8;
	}

	// The size of the image must fit in 32 bits.
	nBytesPerPixel=lpImage->nBitDepth/8;
	if(Info.nWidth*Info.nHeight>0xFFFFFFFFUL/nBytesPerPixel)
	{
		img_free(lpImage);
		return NULL;
	}
	lpImage->nDataSize=Info.nWidth*Info.nHeight*nBytesPerPixel;

	lpImage->pImage=img_malloc(lpImage->nDataSize);
	if(!lpImage->pImage)
	{
		img_free(lpImage);
		return NULL;
	}

	if(Info.nBitCount<=8 && !BMP_ReadPalette(stream, lpCB, &Info, lpImage))
	{
		IMG_Delete(lpImage);
		return NULL;
	}

	lpCB->seek(stream, Info.nDataOffset, IMG_SEEK_SET);
	if(Info.nCompression==BMP_RLE8 || Info.nCompression==BMP_RLE4)
		bRead=BMP_DecodeRLE(stream, lpCB, &Info, lpImage);
	else
		bRead=BMP_ReadRows(stream, lpCB, &Info, lpImage);

	if(!bRead)
	{
		IMG_Delete(lpImage);
		return NULL;
	}

	return lpImage;
}

// BMP_ReadHeaders reads and checks the headers. It returns IMG_FALSE if the
// file is not a bitmap we can load, or is too small to hold the image it
// describes.
static img_bool BMP_ReadHeaders(img_void* stream, IMG_CALLBACKS* lpCB, bmp_info_s* pInfo)
{
	img_byte pFile[BMP_FILE_HEADER_SIZE];
	img_byte pHeader[BMP_V5_HEADER_SIZE];
	img_byte pMasks[16];
	img_long nFileSize=0;
	img_dword nHeaderSize=0, nHeight=0, nColors=0, nMaxColors=0, nMaskBytes=0;
	img_dword nAvailable=0;
	img_dword i=0;

	lpCB->seek(stream, 0, IMG_SEEK_END);
	nFileSize=lpCB->tell(stream);
	lpCB->seek(stream, 0, IMG_SEEK_SET);
	if(nFileSize<BMP_FILE_HEADER_SIZE+BMP_INFO_HEADER_SIZE)
		return IMG_FALSE;

	if(!BMP_Read(stream, lpCB, pFile, BMP_FILE_HEADER_SIZE) ||
		pFile[0]!='B' || pFile[1]!='M')
		return IMG_FALSE;
	pInfo->nDataOffset=BMP_DWord(pFile+10);

	// The header starts with its own size, which tells us its version.
	if(!BMP_Read(stream, lpCB, pHeader, 4))
		return IMG_FALSE;
	nHeaderSize=BMP_DWord(pHeader);
	if(nHeaderSize!=BMP_INFO_HEADER_SIZE && nHeaderSize!=52 && nHeaderSize!=56 &&
		nHeaderSize!=108 && nHeaderSize!=BMP_V5_HEADER_SIZE)
		return IMG_FALSE;
	if(!BMP_Read(stream, lpCB, pHeader+4, nHeaderSize-4))
		return IMG_FALSE;

	pInfo->nWidth=BMP_DWord(pHeader+4);
	nHeight=BMP_DWord(pHeader+8);
	// A negative height means the rows are stored from the top down.
	pInfo->bTopDown=(nHeight&0x80000000UL)!=0;
	pInfo->nHeight=pInfo->bTopDown?(0xFFFFFFFFUL-nHeight)+1:nHeight;
	pInfo->nBitCount=(img_word)BMP_Word(pHeader+14);
	pInfo->nCompression=BMP_DWord(pHeader+16);
	nColors=BMP_DWord(pHeader+32);

	// A negative width shows up here as a very large one.
	if(BMP_Word(pHeader+12)!=1 ||
		!pInfo->nWidth || pInfo->nWidth>0xFFFF ||
		!pInfo->nHeight || pInfo->nHeight>0xFFFF)
		return IMG_FALSE;

	if(pInfo->nBitCount!=1 && pInfo->nBitCount!=4 && pInfo->nBitCount!=8 &&
		pInfo->nBitCount!=16 && pInfo->nBitCount!=24 && pInfo->nBitCount!=32)
		return IMG_FALSE;

	switch(pInfo->nCompression)
	{
	case BMP_RGB:
		break;
	case BMP_RLE8:
	case BMP_RLE4:
		// Compressed bitmaps can't be top-down.
		if(pInfo->nBitCount!=(pInfo->nCompression==BMP_RLE8?8:4) || pInfo->bTopDown)
			return IMG_FALSE;
		break;
	case BMP_BITFIELDS:
	case BMP_ALPHABITFIELDS:
		if(pInfo->nBitCount!=16 && pInfo->nBitCount!=32)
			return IMG_FALSE;
		break;
	default:
		return IMG_FALSE;
	}

	// Color masks.
	if(pInfo->nCompression==BMP_BITFIELDS || pInfo->nCompression==BMP_ALPHABITFIELDS)
	{
		if(nHeaderSize==BMP_INFO_HEADER_SIZE)
		{
			// The masks follow the header.
			nMaskBytes=pInfo->nCompression==BMP_ALPHABITFIELDS?16:12;
			if(!BMP_Read(stream, lpCB, pMasks, nMaskBytes))
				return IMG_FALSE;
			for(i=0; i<nMaskBytes/4; i++)
				pInfo->nMask[i]=BMP_DWord(pMasks+i*4);
		}
		else
		{
			// The masks are part of the header. Alpha needs 56 bytes.
			for(i=0; i<(nHeaderSize>=56?4u:3u); i++)
				pInfo->nMask[i]=BMP_DWord(pHeader+40+i*4);
		}
		if(!(pInfo->nMask[0]|pInfo->nMask[1]|pInfo->nMask[2]))
			return IMG_FALSE;
	}
	else if(pInfo->nBitCount==16)
	{
		pInfo->nMask[0]=0x7C00;
		pInfo->nMask[1]=0x03E0;
		pInfo->nMask[2]=0x001F;
	}
	else if(pInfo->nBitCount==32)
	{
		// The fourth byte is unused without masks, so there is no alpha.
		pInfo->nMask[0]=0x00FF0000UL;
		pInfo->nMask[1]=0x0000FF00UL;
		pInfo->nMask[2]=0x000000FFUL;
	}

	pInfo->nPaletteOffset=BMP_FILE_HEADER_SIZE+nHeaderSize+nMaskBytes;
	if(pInfo->nDataOffset<pInfo->nPaletteOffset ||
		pInfo->nDataOffset>(img_dword)nFileSize)
		return IMG_FALSE;

	if(pInfo->nBitCount<=8)
	{
		// Zero colors means all of them. The palette can't run into the
		// pixel data.
		nMaxColors=1u<<pInfo->nBitCount;
		if(!nColors || nColors>nMaxColors)
			nColors=nMaxColors;
		if(nColors>(pInfo->nDataOffset-pInfo->nPaletteOffset)/4)
			nColors=(pInfo->nDataOffset-pInfo->nPaletteOffset)/4;
		if(!nColors)
			return IMG_FALSE;
		pInfo->nFileColors=nColors;
	}

	// Rows are padded to a multiple of four bytes.
	pInfo->nRowBytes=(pInfo->nWidth*pInfo->nBitCount+7)/8;
	pInfo->nStride=(pInfo->nRowBytes+3)&~(img_dword)3;

	// Uncompressed pixels must all be there, though the last row may lack its
	// padding.
	if(pInfo->nCompression!=BMP_RLE8 && pInfo->nCompression!=BMP_RLE4)
	{
		nAvailable=(img_dword)nFileSize-pInfo->nDataOffset;
		if(nAvailable<pInfo->nRowBytes ||
			pInfo->nHeight-1>(nAvailable-pInfo->nRowBytes)/pInfo->nStride)
			return IMG_FALSE;
	}

	return IMG_TRUE;
}

static img_bool BMP_ReadPalette(img_void* stream, IMG_CALLBACKS* lpCB, const bmp_info_s* pInfo, IMG* lpImage)
{
	img_byte* pPalette=NULL;
	img_dword i=0;

	// There is an entry for every value a pixel can have.
	lpImage->nPaletteEntries=(img_word)(1u<<pInfo->nBitCount);
	lpImage->nPaletteBitDepth=32;
	lpImage->nPaletteFmt=IMGFMT_A8R8G8B8;
	lpImage->nPaletteSize=lpImage->nPaletteEntries*4;
	lpImage->pPalette=img_malloc(lpImage->nPaletteSize);
	if(!lpImage->pPalette)
		return IMG_FALSE;
	memset(lpImage->pPalette, 0, lpImage->nPaletteSize);

	lpCB->seek(stream, pInfo->nPaletteOffset, IMG_SEEK_SET);
	if(!BMP_Read(stream, lpCB, lpImage->pPalette, pInfo->nFileColors*4))
		return IMG_FALSE;

	// We need to change the alpha channel on our palette images, because
	// by default bitmaps are at 0 which is completely transparent.
	pPalette=(img_byte*)lpImage->pPalette;
	for(i=0; i<lpImage->nPaletteEntries; i++)
		pPalette[i*4+3]=0xFF;

	return IMG_TRUE;
}

// BMP_Channel picks one channel out of a pixel and scales it to 8 bits.
static img_byte BMP_Channel(img_dword nPixel, img_dword nMask)
{
	img_dword nMax=nMask, nValue=nPixel&nMask;

	if(!nMask)
		return 0;

	while(!(nMax&1))
	{
		nMax>>=1;
		nValue>>=1;
	}
	while(nMax>0xFF)
	{
		nMax>>=1;
		nValue>>=1;
	}
	return (img_byte)((nValue*255+nMax/2)/nMax);
}

// BMP_ConvertRow converts a row from the file into a row of the image.
static void BMP_ConvertRow(const img_byte* pSrc, img_byte* pDest, const bmp_info_s* pInfo, const IMG* lpImage)
{
	img_dword x=0;
	img_dword nPixel=0;
	img_dword nBytes=lpImage->nBitDepth/8;

	switch(pInfo->nBitCount)
	{
	case 1:
		for(x=0; x<pInfo->nWidth; x++)
			pDest[x]=(img_byte)((pSrc[x/8]>>(7-x%8))&1);
		break;
	case 4:
		for(x=0; x<pInfo->nWidth; x++)
			pDest[x]=(img_byte)((x%2)?(pSrc[x/2]&0x0F):(pSrc[x/2]>>4));
		break;
	case 8:
	case 24:
		memcpy(pDest, pSrc, pInfo->nRowBytes);
		break;
	default: // 16 and 32 bit.
		// 5-5-5 and 5-6-5 are copied as they are.
		if(lpImage->nBitDepth==16)
		{
			memcpy(pDest, pSrc, pInfo->nRowBytes);
			break;
		}
		for(x=0; x<pInfo->nWidth; x++, pDest+=nBytes)
		{
			nPixel=pInfo->nBitCount==16?BMP_Word(pSrc+x*2):BMP_DWord(pSrc+x*4);
			pDest[0]=BMP_Channel(nPixel, pInfo->nMask[2]);
			pDest[1]=BMP_Channel(nPixel, pInfo->nMask[1]);
			pDest[2]=BMP_Channel(nPixel, pInfo->nMask[0]);
			if(nBytes==4)
				pDest[3]=BMP_Channel(nPixel, pInfo->nMask[3]);
		}
		break;
	}
}

// BMP_ReadRows reads uncompressed pixels. The rows are kept in the order they
// have in the file.
static img_bool BMP_ReadRows(img_void* stream, IMG_CALLBACKS* lpCB, const bmp_info_s* pInfo, IMG* lpImage)
{
	img_dword y=0;
	img_dword nDestRow=pInfo->nWidth*(lpImage->nBitDepth/8);
	img_byte pPadding[4];
	img_byte* pLine=(img_byte*)img_malloc(pInfo->nRowBytes);

	if(!pLine)
		return IMG_FALSE;

	for(y=0; y<pInfo->nHeight; y++)
	{
		if(!BMP_Read(stream, lpCB, pLine, pInfo->nRowBytes))
			break;
		BMP_ConvertRow(pLine, (img_byte*)lpImage->pImage+y*nDestRow, pInfo, lpImage);

		if(y+1<pInfo->nHeight &&
			!BMP_Read(stream, lpCB, pPadding, pInfo->nStride-pInfo->nRowBytes))
			break;
	}

	img_free(pLine);
	return y==pInfo->nHeight;
}

// BMP_DecodeRLE decodes RLE4 and RLE8 data. Pixels which the data skips over
// are given the first color. Returns IMG_FALSE if the data ends early or
// goes outside the image.
static img_bool BMP_DecodeRLE(img_void* stream, IMG_CALLBACKS* lpCB, const bmp_info_s* pInfo, IMG* lpImage)
{
	img_byte* pImage=(img_byte*)lpImage->pImage;
	img_bool b4Bit=pInfo->nCompression==BMP_RLE4;
	img_byte pCode[2];
	img_byte pData[256];
	img_dword x=0, y=0; // Where the next pixel goes.
	img_dword nCount=0, nBytes=0, i=0;
	img_byte* pDest=NULL;

	memset(pImage, 0, lpImage->nDataSize);

	while(BMP_Read(stream, lpCB, pCode, 2))
	{
		nCount=pCode[0];
		if(nCount) // A run of one value, or of two alternating ones.
		{
			if(y>=pInfo->nHeight || nCount>pInfo->nWidth-x)
				return IMG_FALSE;
			pDest=pImage+y*pInfo->nWidth+x;
			for(i=0; i<nCount; i++)
			{
				if(b4Bit)
					pDest[i]=(img_byte)((i%2)?(pCode[1]&0x0F):(pCode[1]>>4));
				else
					pDest[i]=pCode[1];
			}
			x+=nCount;
		}
		else if(pCode[1]==0) // End of line.
		{
			x=0;
			y++;
		}
		else if(pCode[1]==1) // End of bitmap.
		{
			return IMG_TRUE;
		}
		else if(pCode[1]==2) // Skip ahead.
		{
			if(!BMP_Read(stream, lpCB, pCode, 2))
				return IMG_FALSE;
			x+=pCode[0];
			y+=pCode[1];
			if(x>pInfo->nWidth || y>pInfo->nHeight)
				return IMG_FALSE;
		}
		else // Absolute mode, the pixels are stored as they are.
		{
			nCount=pCode[1];
			nBytes=b4Bit?(nCount+1)/2:nCount;
			// The data is padded to an even number of bytes.
			if(!BMP_Read(stream, lpCB, pData, nBytes+nBytes%2))
				return IMG_FALSE;
			if(y>=pInfo->nHeight || nCount>pInfo->nWidth-x)
				return IMG_FALSE;
			pDest=pImage+y*pInfo->nWidth+x;
			for(i=0; i<nCount; i++)
			{
				if(b4Bit)
					pDest[i]=(img_byte)((i%2)?(pData[i/2]&0x0F):(pData[i/2]>>4));
				else
					pDest[i]=pData[i];
			}
			x+=nCount;
		}
	}

	// Some files leave out the end of bitmap marker.
	return y>=pInfo->nHeight || (y==pInfo->nHeight-1 && x==pInfo->nWidth);
}
