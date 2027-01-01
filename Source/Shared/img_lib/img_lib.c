// (c) Beem Media. All rights reserved.

#include "img_private.h"
#include "img_lib.h"
#include "img_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The allocator given to IMG_SetAllocator, or NULL to use the CRT.
static IMG_MALLOC_PROC s_pMalloc=NULL;
static IMG_FREE_PROC s_pFree=NULL;

static inline img_long IMG_Clamp(img_long nValue, img_long nMin, img_long nMax)
{
	return nValue>nMax?nMax:nValue<nMin?nMin:nValue;
}

img_bool IMG_FUNC IMG_SetAllocator(IMG_MALLOC_PROC pMalloc, IMG_FREE_PROC pFree)
{
	if((pMalloc==NULL)!=(pFree==NULL))
		return IMG_FALSE;

	s_pMalloc=pMalloc;
	s_pFree=pFree;
	return IMG_TRUE;
}

void* img_malloc(size_t nSize)
{
	return s_pMalloc?s_pMalloc(nSize):malloc(nSize);
}

void img_free(void* pMemory)
{
	if(!pMemory)
		return;

	if(s_pFree)
		s_pFree(pMemory);
	else
		free(pMemory);
}

static IMG* IMG_OpenCallbacks(img_void* stream, IMG_CALLBACKS* lpCB)
{
	IMG* lpImage=NULL;
	img_byte pSignature[8]={0};

	// The first bytes of a file tell us which loader to use.
	lpCB->seek(stream, 0, IMG_SEEK_SET);
	lpCB->read(pSignature, 1, sizeof(pSignature), stream);
	lpCB->seek(stream, 0, IMG_SEEK_SET);

	if(!memcmp(pSignature, "\x89PNG\r\n\x1a\n", 8))
	{
#if IMG_HAS_PNG
		lpImage=IMG_LoadPNGCallbacks(stream, lpCB);
#endif
	}
	else if(!memcmp(pSignature, "BM", 2))
	{
		lpImage=IMG_LoadBMPCallbacks(stream, lpCB);
	}
	else if(!memcmp(pSignature, "GIF87a", 6) || !memcmp(pSignature, "GIF89a", 6))
	{
#if IMG_HAS_GIF
		lpImage=IMG_LoadGIFCallbacks(stream, lpCB);
#endif
	}
	else if(!memcmp(pSignature, "\xFF\xD8\xFF", 3))
	{
#if IMG_HAS_JPG
		lpImage=IMG_LoadJPGCallbacks(stream, lpCB);
#endif
	}
	else
	{
		// TGA has no signature.
		lpImage=IMG_LoadTGACallbacks(stream, lpCB);
	}

	lpCB->close(stream);
	return lpImage;
}

IMG* IMG_FUNC IMG_OpenMemory(img_void* pData, img_dword nSize)
{
	img_void* pFile=NULL;
	IMG_CALLBACKS cb;

	if(!pData || !nSize)
		return NULL;

	pFile=img_file_open(pData, nSize);

	if(!pFile)
		return NULL;

	cb.close=img_file_close;
	cb.read=img_file_read;
	cb.seek=img_file_seek;
	cb.tell=img_file_tell;

	return IMG_OpenCallbacks(pFile, &cb);
}

// IMG_OpenFile reads all of an open file and opens the image in it. The file
// is closed.
static IMG* IMG_OpenFile(FILE* fin)
{
	long nSize=0;
	size_t nRead=0;
	img_void* buffer=NULL;
	IMG* hTemp=NULL;

	// Get the size. This fails for files too big for a long.
	if(!fseek(fin, 0, SEEK_END))
		nSize=ftell(fin);
	if(nSize>0 && !fseek(fin, 0, SEEK_SET))
		buffer=img_malloc((size_t)nSize);
	if(!buffer)
	{
		fclose(fin);
		return NULL;
	}

	// Read the whole file into a buffer.
	nRead=fread(buffer, 1, (size_t)nSize, fin);
	fclose(fin);
	if(nRead==(size_t)nSize)
		hTemp=IMG_OpenMemory(buffer, (img_dword)nSize);

	// The memory must be freed, because it is not
	// freed in IMG_OpenMemory.
	img_free(buffer);
	return hTemp;
}

IMG* IMG_FUNC IMG_OpenA(const char* szFilename)
{
	FILE* fin=NULL;

	if(!szFilename)
		return NULL;

#if defined(_MSC_VER)
	fopen_s(&fin, szFilename, "rb");
#else
	fin=fopen(szFilename, "rb");
#endif
	return fin?IMG_OpenFile(fin):NULL;
}

#if defined(_MSC_VER)
IMG* IMG_FUNC IMG_OpenW(const img_wchar* szFilename)
{
	FILE* fin=NULL;

	if(!szFilename)
		return NULL;

	_wfopen_s(&fin, szFilename, L"rb");
	return fin?IMG_OpenFile(fin):NULL;
}
#endif // _MSC_VER

img_bool IMG_FUNC IMG_Delete(IMG* lpImage)
{
	if(!lpImage)
		return IMG_FALSE;

	// Delete the image data and palette.
	img_free(lpImage->pImage);
	img_free(lpImage->pPalette);

	// Delete the structure.
	img_free(lpImage);
	return IMG_TRUE;
}

img_bool IMG_FUNC IMG_GetPalette(
	IMG* lpImage,
	void* lpDataOut)
{
	if(!lpImage || !lpDataOut || !lpImage->pPalette)
		return 0;

	memcpy(
		lpDataOut,
		lpImage->pPalette,
		lpImage->nPaletteSize);

	return 1;
}

static inline unsigned long IMG_ScaleChannel(unsigned long nValue, float fScale)
{
	return (unsigned long)((float)nValue*fScale);
}

static img_bool IMG_ChangePixelFmt(
	unsigned long* color,
	IMGFMT prevdepth,
	IMGFMT newdepth,
	img_byte extra)
{
	unsigned long r=0, g=0, b=0, a=0;

	if(!color)
		return 0;

	if(prevdepth==newdepth)
		return 1;

	if(newdepth==IMGFMT_PALETTE)
		return 0;

	switch(prevdepth)
	{
	case IMGFMT_X1R5G5B5:
		// Using floating point for the conversion process is more accurate,
		// but slower.
		r=((*color)&0x7C00)>>10;
		g=((*color)&0x03E0)>>5;
		b=((*color)&0x001F)>>0;

		a=extra;
		r=IMG_ScaleChannel(r, 255.0f/31.0f);
		g=IMG_ScaleChannel(g, 255.0f/31.0f);
		b=IMG_ScaleChannel(b, 255.0f/31.0f);
		break;
	case IMGFMT_R5G6B5:
		a = extra;
		r = ((*color)&0xF800)>>11;
		g = ((*color)&0x07E0)>>5;
		b = ((*color)&0x001F)>>0;

		r=IMG_ScaleChannel(r, 255.0f/31.0f);
		g=(g*255)/63; // As a float this truncates full green to 254.
		b=IMG_ScaleChannel(b, 255.0f/31.0f);
		break;
	case IMGFMT_A8R8G8B8:
		// Not 100% sure this is getting the right value.
		a=(char)(((*color)&0xFF000000)>>24);
		extra=(char)a;
	case IMGFMT_R8G8B8:
		a=extra;
		r=((*color)&0x00FF0000)>>16;
		g=((*color)&0x0000FF00)>>8;
		b=((*color)&0x000000FF)>>0;
		break;
	case IMGFMT_B8G8R8:
		a=extra;
		b=((*color)&0x00FF0000)>>16;
		g=((*color)&0x0000FF00)>>8;
		r=((*color)&0x000000FF)>>0;
		break;
	case IMGFMT_A8B8G8R8:
		a=((*color)&0xFF000000)>>24;
		b=((*color)&0x00FF0000)>>16;
		g=((*color)&0x0000FF00)>>8;
		r=((*color)&0x000000FF)>>0;
		break;
	case IMGFMT_PALETTE:
	default:
		return 0;
	}

	switch(newdepth)
	{
		case IMGFMT_X1R5G5B5:
			r=IMG_ScaleChannel(r, 31.0f/255.0f);
			g=IMG_ScaleChannel(g, 31.0f/255.0f);
			b=IMG_ScaleChannel(b, 31.0f/255.0f);
			*color=0;
			*color=((a>0?1:0)<<15)|(r<<10)|(g<<5)|(b<<0);
			break;
		case IMGFMT_R5G6B5:
			r=IMG_ScaleChannel(r, 31.0f/255.0f);
			g=IMG_ScaleChannel(g, 63.0f/255.0f);
			b=IMG_ScaleChannel(b, 31.0f/255.0f);
			*color=0;
			*color=(r<<11)|(g<<5)|(b<<0);
			break;
		case IMGFMT_R8G8B8:
		case IMGFMT_A8R8G8B8:
			*color=(a<<24)|(r<<16)|(g<<8)|(b<<0);
			break;
		case IMGFMT_B8G8R8:
		case IMGFMT_A8B8G8R8:
			*color=(a<<24)|(b<<16)|(g<<8)|(r<<0);
			break;
		default:
			return 0;
	}
	return 1;
}

static int IMG_GetPixel(
	IMG* lpImage,
	unsigned long* lpPix,
	img_long x,
	img_long y,
	IMGFMT Format,
	unsigned char nExtra)
{
	IMGORIENT nSrcOrient=lpImage->nOrient;
	IMGFMT nSrcFormat=IMGFMT_NONE;
	img_long iHeight=0, iWidth=0;
	unsigned long nSource=0;
	unsigned long nSourceColor=0, nSourceCMEntry=0;

	if(!lpImage)
		return 0;

	iHeight=lpImage->nHeight;
	iWidth=lpImage->nWidth;

	if(x>=iWidth)
		x=iWidth-1;
	if(y>=iHeight)
		y=iHeight-1;

	if(x<0)
		x=0;
	if(y<0)
		y=0;

	// The offset can be too big for a signed type, so it is unsigned.
	switch(nSrcOrient)
	{
	case IMGORIENT_BOTTOMLEFT:
		nSource=(unsigned long)iWidth*(iHeight-y-1) + x;
		break;
	case IMGORIENT_BOTTOMRIGHT:
		nSource=(unsigned long)iWidth*(iHeight-1-y) + (iWidth-x-1);
		break;
	case IMGORIENT_TOPLEFT:
		nSource=(unsigned long)iWidth*y + x;
		break;
	case IMGORIENT_TOPRIGHT:
		nSource=(unsigned long)iWidth*y + (iWidth-x-1);
		break;
	default:
		return 0;
	}

	nSource*=lpImage->nBitDepth/8;

	memcpy(&nSourceColor, (void*)((img_byte*)lpImage->pImage+nSource), lpImage->nBitDepth/8);
	if(Format==IMGFMT_PALETTE)
	{
		// IMG_CopyBits only allows this when the source has a palette.
		if(lpPix)
			*lpPix=nSourceColor;
		return 1;
	}
	if(lpImage->nDataFmt==IMGFMT_PALETTE)
	{
		nSourceCMEntry=nSourceColor;
		nSourceColor=0;
		memcpy(&nSourceColor, (void*)((img_byte*)lpImage->pPalette+nSourceCMEntry*(lpImage->nPaletteBitDepth/8)), (lpImage->nPaletteBitDepth/8));
		nSrcFormat=lpImage->nPaletteFmt;
	}
	else
		nSrcFormat=lpImage->nDataFmt;
	IMG_ChangePixelFmt(&nSourceColor, nSrcFormat, Format, nExtra);
	if(lpPix)
		*lpPix=nSourceColor;

	return 1;
}

static img_bool IMG_GetPixelFilter(
	IMG* lpImage,
	unsigned short nSampleLevel,
	unsigned long* lpPix,
	img_long x,
	img_long y,
	IMGFMT Format,
	unsigned char nExtra)
{
	unsigned long nPixel=0;
	unsigned long nCTR=0, nCTG=0, nCTB=0, nCTA=0;
	img_long nSide=0, over=0, under=0;
	unsigned long nNumPix=0;

	if(nSampleLevel==0)
		return IMG_GetPixel(lpImage, lpPix, x, y, Format, nExtra);

	// Average a square block, no more than 32 pixels on a side.
	nSide=1L<<(nSampleLevel<5?nSampleLevel:5);
	nNumPix=(unsigned long)(nSide*nSide);

	for(under=0; under<nSide; under++)
	{
		for(over=0; over<nSide; over++)
		{
			nPixel=0;
			IMG_GetPixel(lpImage, &nPixel, x+over, y+under, IMGFMT_A8R8G8B8, nExtra);
			nCTA+=(0xFF000000&nPixel)>>24;
			nCTR+=(0x00FF0000&nPixel)>>16;
			nCTG+=(0x0000FF00&nPixel)>>8;
			nCTB+=(0x000000FF&nPixel)>>0;
		}
	}

	if(lpPix)
	{
		*lpPix=((nCTA/nNumPix)<<24)|((nCTR/nNumPix)<<16)|((nCTG/nNumPix)<<8)|(nCTB/nNumPix);
		IMG_ChangePixelFmt(lpPix, IMGFMT_A8R8G8B8, Format, nExtra);
	}
	return 1;
}

img_bool IMG_FUNC IMG_CopyBits(
	IMG* lpImage,
	IMG_DEST_RECT* pDest,
	IMGFILTER Filter,
	IMG_RECT* prcSrc,
	img_byte nExtra)
{
	img_byte nDestBitDepth=0;
	img_long nSrcWidth=0, nSrcHeight=0;
	float fWidthRatio=0.0f, fHeightRatio=0.0f;
	img_short nFilterLevel=0;
	img_long x=0, y=0;
	img_dword nDest=0;
	img_dword nPix=0;
	float fSrcX=0.0f, fSrcY=0.0f;

	IMG_RECT rcSrc;

	if(!lpImage || !pDest || !pDest->pImage)
		return IMG_FALSE;

	// Only an image with a palette has indices to copy.
	if(pDest->nFormat==IMGFMT_PALETTE && lpImage->nDataFmt!=IMGFMT_PALETTE)
		return IMG_FALSE;

	if(!prcSrc)
	{
		rcSrc.top=rcSrc.left=0;
		rcSrc.right=lpImage->nWidth;
		rcSrc.bottom=lpImage->nHeight;
	}
	else
		rcSrc=*prcSrc;

	// Make sure the source rectangle is valid.
	rcSrc.left=IMG_Clamp(rcSrc.left, 0, lpImage->nWidth);
	rcSrc.right=IMG_Clamp(rcSrc.right, 0, lpImage->nWidth);
	rcSrc.top=IMG_Clamp(rcSrc.top, 0, lpImage->nHeight);
	rcSrc.bottom=IMG_Clamp(rcSrc.bottom, 0, lpImage->nHeight);
	// Make sure the dest rectangle is valid.
	pDest->rcCopy.left=IMG_Clamp(pDest->rcCopy.left, 0, (img_long)pDest->nWidth);
	pDest->rcCopy.right=IMG_Clamp(pDest->rcCopy.right, 0, (img_long)pDest->nWidth);
	pDest->rcCopy.top=IMG_Clamp(pDest->rcCopy.top, 0, (img_long)pDest->nHeight);
	pDest->rcCopy.bottom=IMG_Clamp(pDest->rcCopy.bottom, 0, (img_long)pDest->nHeight);

	// We need to know the bitdepth of the destination
	// for copying purposes.
	switch(pDest->nFormat)
	{
	case IMGFMT_PALETTE:
		nDestBitDepth=8;
		break;
	case IMGFMT_X1R5G5B5:
	case IMGFMT_R5G6B5:
		nDestBitDepth=16;
		break;
	case IMGFMT_R8G8B8:
	case IMGFMT_B8G8R8:
		nDestBitDepth=24;
		break;
	case IMGFMT_A8B8G8R8:
	case IMGFMT_A8R8G8B8:
		nDestBitDepth=32;
		break;
	default:
		return IMG_FALSE;
	}

	// If the pitch was specified as zero we are going to assume
	// that means that the pitch is the same as the width.
	if(pDest->nPitch==0)
		pDest->nPitch=pDest->nWidth*nDestBitDepth/8;

	nSrcWidth=rcSrc.right-rcSrc.left;
	nSrcHeight=rcSrc.bottom-rcSrc.top;

	// Find the width and height ratio to determine how much stretching should be done.
	// A destination one pixel wide or tall just gets the first one.
	if(pDest->nWidth>1)
		fWidthRatio=(float)(nSrcWidth-1)/(float)(pDest->nWidth-1);
	if(pDest->nHeight>1)
		fHeightRatio=(float)(nSrcHeight-1)/(float)(pDest->nHeight-1);

	// If we are doing linear filtering we need to find the average
	// ratio so we can find out how much filtering we need to do.
	// Palette indices can't be averaged.
	if(Filter==IMGFILTER_LINEAR && pDest->nFormat!=IMGFMT_PALETTE)
	{
		img_long nAveRatio=(img_long)(fWidthRatio+fHeightRatio)/2;
		nFilterLevel=0;
		while((nAveRatio/=2)>0)
			nFilterLevel++;
	}
	else
	{
		nFilterLevel=0;
	}

	// For each pixel for the destination we do the following procedure:
	for(y=pDest->rcCopy.top; y<pDest->rcCopy.bottom; y++)
	{
		for(x=pDest->rcCopy.left; x<pDest->rcCopy.right; x++)
		{
			// We calculate where the destination pixel will go
			// based on what the orientation is.
			switch(pDest->nOrient)
			{
			case IMGORIENT_BOTTOMLEFT:
				nDest=pDest->nPitch*(pDest->nHeight-(y+1))+x*(nDestBitDepth/8);
				break;
			case IMGORIENT_BOTTOMRIGHT:
				nDest=pDest->nPitch*(pDest->nHeight-1-y) + (pDest->nWidth-x-1)*(nDestBitDepth/8);
				break;
			case IMGORIENT_TOPLEFT:
				nDest=y*pDest->nPitch + x*(nDestBitDepth/8);
				break;
			case IMGORIENT_TOPRIGHT:
				nDest=pDest->nPitch*y + (pDest->nWidth-x-1)*(nDestBitDepth/8);
				break;
			default:
				return 0;
			}

			nPix=0x00000000l;
			// Then we calculate where the source pixel would be located.
			fSrcX=x*fWidthRatio+rcSrc.left;
			fSrcY=y*fHeightRatio+rcSrc.top;

			// We get that pixel (the function converts it to the format we want).
			// Then we copy it to the destination.
			IMG_GetPixelFilter(lpImage, nFilterLevel, &nPix, (img_long)fSrcX, (img_long)fSrcY, pDest->nFormat, nExtra);
			memcpy((void*)((img_byte*)pDest->pImage+nDest), &nPix, nDestBitDepth/8);
		}
	}

	return IMG_TRUE;
}

img_bool IMG_FUNC IMG_GetDesc(
	IMG* lpImage,
	IMG_DESC* lpDescript)
{
	if(!lpImage || !lpDescript)
		return 0;

	lpDescript->Width=lpImage->nWidth;
	lpDescript->Height=lpImage->nHeight;
	lpDescript->Format=lpImage->nDataFmt;
	lpDescript->BitsPerPixel=lpImage->nBitDepth;
	lpDescript->NumPaletteEntries=lpImage->nPaletteEntries;
	lpDescript->PaletteBitDepth=lpImage->nPaletteBitDepth;
	lpDescript->PaletteFormat=lpImage->nPaletteFmt;
	return 1;
}
