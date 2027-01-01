// (c) Beem Media. All rights reserved.

#include "img_private.h"

#include <string.h>

// Definitions and types used by TGAs.
static inline IMGORIENT TGA_ImageOrigin(img_byte nImageDesc)
{
	// Bit 4 means right to left and bit 5 means top to bottom.
	switch(nImageDesc&0x30)
	{
	case 0x10:
		return IMGORIENT_BOTTOMRIGHT;
	case 0x20:
		return IMGORIENT_TOPLEFT;
	case 0x30:
		return IMGORIENT_TOPRIGHT;
	default:
		return IMGORIENT_BOTTOMLEFT;
	}
}

// TGA Header
typedef struct TGAHEADER{
	img_byte nIDSize;
	img_byte nColorMapType;
	img_byte nImageType;
	// Color Map Info.
	img_word nFirstCMIndex;
	img_word nNumCMEntries;
	img_byte nCMEntrySize;
	// Image Specifications.
	img_word nXOrigin;
	img_word nYOrigin;
	img_word nWidth;
	img_word nHeight;
	img_byte nBitsPerPixel;
	img_byte nImageDesc;
}TGAHEADER;

// Prototypes for some private TGA functions.
static img_bool TGA_ReadHeader(
	img_void* stream,
	IMG_CALLBACKS* lpCB,
	TGAHEADER* pHeader);

static img_bool TGA_ReadRLEData(
	img_void* stream,
	IMG_CALLBACKS* lpCB,
	IMG* lpImage);

static img_bool TGA_ExpandGrayscale(IMG* lpImage);

static void TGA_FixEmptyAlpha(IMG* lpImage);

IMG* IMG_LoadTGACallbacks(img_void* stream, IMG_CALLBACKS* lpCB)
{
	IMG* lpImage=NULL;
	TGAHEADER Header;
	char szImageID[255];
	img_dword nEntrySize=0;
	img_dword nFileColors=0;
	img_dword nSkip=0;
	img_dword nChunk=0;
	img_bool bColorMapped=IMG_FALSE;

	if(!stream || !lpCB)
		return NULL;

	lpImage=(IMG*)img_malloc(sizeof(IMG));
	if(!lpImage)
		return NULL;

	memset(lpImage, 0, sizeof(IMG));
	memset(&Header, 0, sizeof(TGAHEADER));

	// Read the header. This function also ensures that we have a
	// valid TGA file, so if it fails there is no TGA.
	if(!TGA_ReadHeader(stream, lpCB, &Header))
	{
		img_free(lpImage);
		return NULL;
	}

	// Copy the data into our image structure.
	lpImage->nWidth=Header.nWidth;
	lpImage->nHeight=Header.nHeight;
	// 15 bit pixels are stored the same way as 16 bit ones.
	if(Header.nBitsPerPixel==15)
		Header.nBitsPerPixel=16;
	bColorMapped=Header.nImageType==1 || Header.nImageType==9;
	lpImage->nBitDepth=Header.nBitsPerPixel;
	lpImage->nOrient=TGA_ImageOrigin(Header.nImageDesc);
	lpImage->nDataSize=(img_dword)Header.nWidth*Header.nHeight*(Header.nBitsPerPixel/8);

	// The header has been read, so the image ID is next.
	if(lpCB->read(szImageID, 1, Header.nIDSize, stream)!=Header.nIDSize)
	{
		IMG_Delete(lpImage);
		return NULL;
	}

	// Now read the color map data if it exists.
	if(bColorMapped)
	{
		// Make room for every value a pixel can have, so that no pixel can
		// refer past the end. Colors the file doesn't supply are zero.
		if(Header.nCMEntrySize==15)
			Header.nCMEntrySize=16;
		nEntrySize=Header.nCMEntrySize/8;
		nFileColors=Header.nNumCMEntries*nEntrySize;
		lpImage->nPaletteBitDepth=Header.nCMEntrySize;
		lpImage->nPaletteEntries=256;
		lpImage->nPaletteSize=256*nEntrySize;
		lpImage->pPalette=img_malloc(lpImage->nPaletteSize);
		if(!lpImage->pPalette)
		{
			IMG_Delete(lpImage);
			return NULL;
		}
		memset(lpImage->pPalette, 0, lpImage->nPaletteSize);

		// The colors in the file start at the first color map index.
		if(lpCB->read(
			(img_byte*)lpImage->pPalette+Header.nFirstCMIndex*nEntrySize,
			1,
			nFileColors,
			stream)!=nFileColors)
		{
			IMG_Delete(lpImage);
			return NULL;
		}
	}
	else if(Header.nColorMapType)
	{
		// Other image types may carry a color map they don't use.
		nSkip=(img_dword)Header.nNumCMEntries*((Header.nCMEntrySize+7)/8);
		while(nSkip)
		{
			nChunk=nSkip<sizeof(szImageID)?nSkip:(img_dword)sizeof(szImageID);
			if(lpCB->read(szImageID, 1, nChunk, stream)!=nChunk)
			{
				IMG_Delete(lpImage);
				return NULL;
			}
			nSkip-=nChunk;
		}
	}

	// Read the image data.
	lpImage->pImage=img_malloc(lpImage->nDataSize);
	if(!lpImage->pImage)
	{
		IMG_Delete(lpImage);
		return NULL;
	}
	// Read the data.  If the data is compressed we need to decode.
	if((Header.nImageType >= 9) && (Header.nImageType <=11))
	{
		if(!TGA_ReadRLEData(stream, lpCB, lpImage))
		{
			IMG_Delete(lpImage);
			return NULL;
		}
	}
	else
	{
		if(lpCB->read(
			lpImage->pImage,
			1,
			lpImage->nDataSize,
			stream)!=lpImage->nDataSize)
		{
			IMG_Delete(lpImage);
			return NULL;
		}
	}

	switch(Header.nBitsPerPixel)
	{
	case 8:
	{
		lpImage->nDataFmt=IMGFMT_PALETTE;
		switch(Header.nCMEntrySize)
		{
		case 16:
			lpImage->nPaletteFmt=IMGFMT_X1R5G5B5;
			break;
		case 24:
			lpImage->nPaletteFmt=IMGFMT_R8G8B8;
			break;
		case 32:
			lpImage->nPaletteFmt=IMGFMT_A8R8G8B8;
			break;
		default:
			lpImage->nPaletteFmt=IMGFMT_NONE;
			break;
		}
		break;
	}
	case 16:
		lpImage->nDataFmt=IMGFMT_X1R5G5B5;
		lpImage->nPaletteFmt=IMGFMT_NONE;
		break;
	case 24:
		lpImage->nDataFmt=IMGFMT_R8G8B8;
		lpImage->nPaletteFmt=IMGFMT_NONE;
		break;
	case 32:
		lpImage->nDataFmt=IMGFMT_A8R8G8B8;
		lpImage->nPaletteFmt=IMGFMT_NONE;
		break;
	default:
		lpImage->nDataFmt=IMGFMT_NONE;
		lpImage->nPaletteFmt=IMGFMT_NONE;
		break;
	}

	// The low bits of the descriptor give the number of alpha bits.
	if(Header.nBitsPerPixel==32 && !(Header.nImageDesc&0x0F))
		TGA_FixEmptyAlpha(lpImage);

	// There is no grayscale pixel format, so expand it to RGB.
	if(Header.nImageType==3 || Header.nImageType==11)
	{
		if(!TGA_ExpandGrayscale(lpImage))
		{
			IMG_Delete(lpImage);
			return NULL;
		}
	}

	return lpImage;
}

// Private Functions.

// TGA_ReadHeader reads the header of the TGA file. Other than an optional
// footer, TGA files have nothing that identifies them, so every field of
// the header is checked, as well as whether the file is big enough to hold
// the image it describes. Returns IMG_TRUE if the file can be loaded as a
// TGA file, otherwise IMG_FALSE.
static img_bool TGA_ReadHeader(
	img_void* stream,
	IMG_CALLBACKS* lpCB,
	TGAHEADER* pHeader)
{
	img_byte h[18];
	img_long nFileSize=0;
	img_dword nBytesPerPixel=0;
	img_dword nPixels=0;
	img_dword nDataOffset=0;
	img_dword nAvailable=0;

	lpCB->seek(stream, 0, IMG_SEEK_END);
	nFileSize=lpCB->tell(stream);
	lpCB->seek(stream, 0, IMG_SEEK_SET);
	if(nFileSize<18 || lpCB->read(h, 1, 18, stream)!=18)
		return IMG_FALSE;

	// The values in the file are little endian.
	pHeader->nIDSize=h[0];
	pHeader->nColorMapType=h[1];
	pHeader->nImageType=h[2];
	// Color map info.
	pHeader->nFirstCMIndex=(img_word)(h[3]|(h[4]<<8));
	pHeader->nNumCMEntries=(img_word)(h[5]|(h[6]<<8));
	pHeader->nCMEntrySize=h[7];
	// Image specifications.
	pHeader->nXOrigin=(img_word)(h[8]|(h[9]<<8));
	pHeader->nYOrigin=(img_word)(h[10]|(h[11]<<8));
	pHeader->nWidth=(img_word)(h[12]|(h[13]<<8));
	pHeader->nHeight=(img_word)(h[14]|(h[15]<<8));
	pHeader->nBitsPerPixel=h[16];
	pHeader->nImageDesc=h[17];

	// The top two bits of the image descriptor must be zero.
	if(!pHeader->nWidth || !pHeader->nHeight || (pHeader->nImageDesc&0xC0))
		return IMG_FALSE;

	switch(pHeader->nImageType)
	{
	case 1: // Color mapped.
	case 9:
		if(pHeader->nColorMapType!=1 || pHeader->nBitsPerPixel!=8)
			return IMG_FALSE;
		if(!pHeader->nNumCMEntries ||
			pHeader->nFirstCMIndex+pHeader->nNumCMEntries>256)
			return IMG_FALSE;
		if(pHeader->nCMEntrySize!=15 &&
			pHeader->nCMEntrySize!=16 &&
			pHeader->nCMEntrySize!=24 &&
			pHeader->nCMEntrySize!=32)
			return IMG_FALSE;
		break;
	case 2: // True color.
	case 10:
		if(pHeader->nColorMapType>1)
			return IMG_FALSE;
		// A color map is allowed, but its entries must make sense.
		if(pHeader->nColorMapType==1 &&
			pHeader->nCMEntrySize!=15 &&
			pHeader->nCMEntrySize!=16 &&
			pHeader->nCMEntrySize!=24 &&
			pHeader->nCMEntrySize!=32)
			return IMG_FALSE;
		if(pHeader->nBitsPerPixel!=15 &&
			pHeader->nBitsPerPixel!=16 &&
			pHeader->nBitsPerPixel!=24 &&
			pHeader->nBitsPerPixel!=32)
			return IMG_FALSE;
		break;
	case 3: // Grayscale.
	case 11:
		if(pHeader->nColorMapType!=0 || pHeader->nBitsPerPixel!=8)
			return IMG_FALSE;
		break;
	default:
		return IMG_FALSE;
	}

	// The size of the decoded image must fit in 32 bits.
	nBytesPerPixel=(pHeader->nBitsPerPixel+7)/8;
	nPixels=(img_dword)pHeader->nWidth*pHeader->nHeight;
	if(nPixels>0xFFFFFFFFUL/nBytesPerPixel)
		return IMG_FALSE;
	// Grayscale is decoded to three bytes per pixel.
	if((pHeader->nImageType==3 || pHeader->nImageType==11) &&
		nPixels>0xFFFFFFFFUL/3)
		return IMG_FALSE;

	nDataOffset=18+pHeader->nIDSize;
	if(pHeader->nColorMapType)
		nDataOffset+=(img_dword)pHeader->nNumCMEntries*((pHeader->nCMEntrySize+7)/8);
	if(nDataOffset>(img_dword)nFileSize)
		return IMG_FALSE;
	nAvailable=(img_dword)nFileSize-nDataOffset;

	if(pHeader->nImageType<9)
		return nPixels<=nAvailable/nBytesPerPixel;

	// For RLE, one packet covers at most 128 pixels.
	return (nPixels/128+(nPixels%128!=0))*(nBytesPerPixel+1)<=nAvailable;
}

// TGA_ReadRLEData reads RLE data out of the file, decompressing it as it goes
// along. lpImage->pImage needs to be allocated to lpImage->nDataSize bytes.
// Returns IMG_FALSE if the data ends early or does not fit in the image.
static img_bool TGA_ReadRLEData(img_void* stream, IMG_CALLBACKS* lpCB, IMG* lpImage)
{
	img_byte* pDest=(img_byte*)lpImage->pImage;
	img_byte pPixel[4];
	img_byte nPacket=0;
	img_dword nBPP=lpImage->nBitDepth/8;
	img_dword nDecodePos=0;
	img_dword nBytes=0;
	img_dword i=0;

	while(nDecodePos<lpImage->nDataSize)
	{
		// Read the encoding byte.
		if(lpCB->read(&nPacket, 1, 1, stream)!=1)
			return IMG_FALSE;

		// The length of the data is the low 7 bits plus 1.
		nBytes=((nPacket&0x7F)+1)*nBPP;
		if(nBytes>lpImage->nDataSize-nDecodePos)
			return IMG_FALSE;

		// The high bit is the compression mode.
		if(nPacket&0x80)
		{
			// If compressed, one pixel is repeated.
			if(lpCB->read(pPixel, 1, nBPP, stream)!=nBPP)
				return IMG_FALSE;
			for(i=0; i<nBytes; i+=nBPP)
				memcpy(pDest+nDecodePos+i, pPixel, nBPP);
		}
		else
		{
			// Otherwise we simply read the data.
			if(lpCB->read(pDest+nDecodePos, 1, nBytes, stream)!=nBytes)
				return IMG_FALSE;
		}
		nDecodePos+=nBytes;
	}

	return IMG_TRUE;
}

// TGA_ExpandGrayscale replaces the 8 bit grayscale data in lpImage with 24 bit
// RGB data. Returns IMG_FALSE, leaving the image as it was, if there isn't
// enough memory.
static img_bool TGA_ExpandGrayscale(IMG* lpImage)
{
	const img_byte* pGray=(const img_byte*)lpImage->pImage;
	img_dword nPixels=lpImage->nDataSize;
	img_byte* pRGB=(img_byte*)img_malloc(nPixels*3);
	img_dword i=0;

	if(!pRGB)
		return IMG_FALSE;

	for(i=0; i<nPixels; i++)
		memset(pRGB+i*3, pGray[i], 3);

	img_free(lpImage->pImage);
	lpImage->pImage=pRGB;
	lpImage->nDataSize=nPixels*3;
	lpImage->nBitDepth=24;
	lpImage->nDataFmt=IMGFMT_R8G8B8;
	lpImage->nPaletteFmt=IMGFMT_NONE;

	return IMG_TRUE;
}

// TGA_FixEmptyAlpha makes a 32 bit image opaque if every alpha value is zero.
// Some programs write such files, declaring no alpha bits, and they would
// otherwise be completely transparent. Only call this when the header declares
// no alpha bits.
static void TGA_FixEmptyAlpha(IMG* lpImage)
{
	img_byte* pData=(img_byte*)lpImage->pImage;
	img_dword i=0;

	for(i=3; i<lpImage->nDataSize; i+=4)
	{
		if(pData[i])
			return;
	}

	for(i=3; i<lpImage->nDataSize; i+=4)
		pData[i]=255;
}
