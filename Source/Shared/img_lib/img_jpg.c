// (c) Beem Media. All rights reserved.

#include "img_private.h"
#include "img_config.h"

#if IMG_HAS_JPG

#include <stdio.h> // Must be included before jpeglib.h.

#include <jerror.h>
#include <jpeglib.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#define JPG_BUFFER_SIZE 4096

// libjpeg reports fatal errors through a callback which must not return.
typedef struct jpg_error{
	struct jpeg_error_mgr pub;
	jmp_buf mark;
}jpg_error;

// A libjpeg data source which reads through the img_lib callbacks.
typedef struct jpg_source{
	struct jpeg_source_mgr pub;
	img_void* stream;
	IMG_CALLBACKS* lpCB;
	JOCTET buffer[JPG_BUFFER_SIZE];
}jpg_source;

static void jpg_error_exit(j_common_ptr cinfo)
{
	longjmp(((jpg_error*)cinfo->err)->mark, 1);
}

static void jpg_output_message(j_common_ptr cinfo)
{
	(void)cinfo; // A library shouldn't be printing anything.
}

// Warnings are ignored, except the one saying that image data is missing.
static void jpg_emit_message(j_common_ptr cinfo, int msg_level)
{
	if(msg_level<0 && cinfo->err->msg_code==JWRN_HIT_MARKER)
		jpg_error_exit(cinfo);
}

static void jpg_init_source(j_decompress_ptr cinfo)
{
	(void)cinfo;
}

static boolean jpg_fill_input_buffer(j_decompress_ptr cinfo)
{
	jpg_source* src=(jpg_source*)cinfo->src;
	size_t nRead=src->lpCB->read(src->buffer, 1, JPG_BUFFER_SIZE, src->stream);

	if(nRead==0)
	{
		// The file is truncated. This doesn't return.
		jpg_error_exit((j_common_ptr)cinfo);
	}

	src->pub.next_input_byte=src->buffer;
	src->pub.bytes_in_buffer=nRead;
	return TRUE;
}

static void jpg_skip_input_data(j_decompress_ptr cinfo, long num_bytes)
{
	struct jpeg_source_mgr* src=cinfo->src;

	if(num_bytes<=0)
		return;

	while(num_bytes>(long)src->bytes_in_buffer)
	{
		num_bytes-=(long)src->bytes_in_buffer;
		jpg_fill_input_buffer(cinfo);
	}
	src->next_input_byte+=num_bytes;
	src->bytes_in_buffer-=num_bytes;
}

static void jpg_term_source(j_decompress_ptr cinfo)
{
	(void)cinfo;
}

IMG* IMG_LoadJPGCallbacks(img_void* stream, IMG_CALLBACKS* lpCB)
{
	struct jpeg_decompress_struct cinfo;
	jpg_error err;
	jpg_source src;
	IMG* pImage=NULL;

	// Only the public libjpeg API is used, so this works with an unmodified library.

	// Seek to the beginning of the file.
	lpCB->seek(stream, 0, IMG_SEEK_SET);

	pImage=(IMG*)img_malloc(sizeof(IMG));
	if(!pImage)
		return NULL;
	memset(pImage, 0, sizeof(IMG));

	memset(&cinfo, 0, sizeof(cinfo));
	cinfo.err=jpeg_std_error(&err.pub);
	err.pub.error_exit=jpg_error_exit;
	err.pub.output_message=jpg_output_message;
	err.pub.emit_message=jpg_emit_message;

	// libjpeg jumps back here if it fails.
	if(setjmp(err.mark))
	{
		jpeg_destroy_decompress(&cinfo);
		IMG_Delete(pImage);
		return NULL;
	}

	jpeg_create_decompress(&cinfo);

	src.pub.init_source=jpg_init_source;
	src.pub.fill_input_buffer=jpg_fill_input_buffer;
	src.pub.skip_input_data=jpg_skip_input_data;
	src.pub.resync_to_restart=jpeg_resync_to_restart;
	src.pub.term_source=jpg_term_source;
	src.pub.next_input_byte=NULL;
	src.pub.bytes_in_buffer=0;
	src.stream=stream;
	src.lpCB=lpCB;
	cinfo.src=&src.pub;

	jpeg_read_header(&cinfo, TRUE);
	// The size of the decoded image must fit in 32 bits.
	if((img_dword)cinfo.image_width*cinfo.image_height>0xFFFFFFFFUL/3)
		longjmp(err.mark, 1);
	cinfo.out_color_space=JCS_RGB;
	jpeg_start_decompress(&cinfo);

	pImage->nBitDepth=24;
	pImage->nDataFmt=IMGFMT_B8G8R8; // The RGB image format for JPEGs is backwards; it is B8G8R8 in the img_lib format.
	pImage->nWidth=(img_word)cinfo.output_width;
	pImage->nHeight=(img_word)cinfo.output_height;
	pImage->nDataSize=(img_dword)pImage->nWidth*pImage->nHeight*3;
	pImage->nOrient=IMGORIENT_TOPLEFT;
	pImage->pImage=img_malloc(pImage->nDataSize);

	if(!pImage->pImage)
		longjmp(err.mark, 1);

	while(cinfo.output_scanline<cinfo.output_height)
	{
		JSAMPROW pRow=(JSAMPROW)pImage->pImage+(size_t)cinfo.output_scanline*pImage->nWidth*3;
		jpeg_read_scanlines(&cinfo, &pRow, 1);
	}

	jpeg_finish_decompress(&cinfo);
	jpeg_destroy_decompress(&cinfo);
	return pImage;
}

#endif // IMG_HAS_JPG
