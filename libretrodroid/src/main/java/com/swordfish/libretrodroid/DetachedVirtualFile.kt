package com.swordfish.libretrodroid

// A length of -1 shows the file to its end (VFSFile::NO_LENGTH).
internal data class DetachedVirtualFile(
    val virtualPath: String,
    val fileDescriptor: Int,
    val offset: Long,
    val length: Long,
)
