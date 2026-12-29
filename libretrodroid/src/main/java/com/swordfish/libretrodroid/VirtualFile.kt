package com.swordfish.libretrodroid

import android.os.ParcelFileDescriptor

/** Shows [length] bytes of the file from [offset], or the file to its end when [length] is null. */
data class VirtualFile(
    val virtualPath: String,
    val fileDescriptor: ParcelFileDescriptor,
    val offset: Long = 0,
    val length: Long? = null,
)
