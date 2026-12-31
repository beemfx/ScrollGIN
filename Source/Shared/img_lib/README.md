# img_lib

A small image loading library in C. It loads BMP, TGA, PNG, JPG and GIF images
from a file or from memory, and copies their pixels into a buffer in the format
and size you ask for. It is MIT licensed; see [LICENSE](LICENSE).

## Adding it to a project

Add the files in this folder to your project and include `img_lib.h`. They
compile as C or C++. BMP and TGA need nothing else.

## PNG, JPG and GIF

These need other libraries, which are not in this folder.

| Format | Library | Header that turns it on |
| --- | --- | --- |
| PNG | libpng (which needs zlib) | `png.h` |
| JPG | libjpeg or libjpeg-turbo | `jpeglib.h` |
| GIF | giflib 5 or later | `gif_lib.h` |

Put the library's headers on your include path and link the library. A format is
built when its header is found, so no compiler defines are needed. To leave a
format out even though its header is there, define `IMG_HAS_PNG`, `IMG_HAS_JPG`
or `IMG_HAS_GIF` as `0`.

## Loading an image

```c
HIMG image = IMG_OpenA("picture.tga"); /* Or IMG_OpenMemory(data, size). */
if (image)
{
    IMG_DESC desc;
    IMG_DEST_RECT dest = {0};

    IMG_GetDesc(image, &desc);

    dest.nWidth = desc.Width;
    dest.nHeight = desc.Height;
    dest.nPitch = desc.Width * 4;      /* Bytes per row. */
    dest.nFormat = IMGFMT_A8R8G8B8;
    dest.nOrient = IMGORIENT_TOPLEFT;
    dest.rcCopy.right = desc.Width;    /* The part of the buffer to fill. */
    dest.rcCopy.bottom = desc.Height;
    dest.pImage = malloc((size_t)desc.Height * dest.nPitch);

    if (dest.pImage)
    {
        /* NULL copies the whole image. 0xFF is the alpha for images without any. */
        IMG_CopyBits(image, &dest, IMGFILTER_NONE, NULL, 0xFF);
        /* Use the pixels, then free them. */
        free(dest.pImage);
    }

    IMG_Delete(image);
}
```

To stretch or shrink the image, give the destination a different size.
`IMGFILTER_LINEAR` smooths the result when shrinking.

On Microsoft's compiler `IMG_OpenW` takes a wide file name, and `IMG_Open`
follows `_UNICODE`.

## Memory

The library uses `malloc` and `free` unless you give it something else. Call
`IMG_SetAllocator` before opening any images:

```c
IMG_SetAllocator(my_malloc, my_free); /* Both must be __cdecl. */
```

This covers the images, the library's own working memory, and libpng and zlib.
giflib and libjpeg have no allocator hooks, so their temporary memory still
comes from `malloc` while an image is loading.

## Compilers

The library is used with Microsoft's compiler and Clang. Functions are declared
`__cdecl`; if your compiler does not have that, change `IMG_FUNC` in
`img_lib_types.h`.
