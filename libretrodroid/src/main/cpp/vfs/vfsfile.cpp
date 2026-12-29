/*
 *     Copyright (C) 2021  Filippo Scognamiglio
 *
 *     This program is free software: you can redistribute it and/or modify
 *     it under the terms of the GNU General Public License as published by
 *     the Free Software Foundation, either version 3 of the License, or
 *     (at your option) any later version.
 *
 *     This program is distributed in the hope that it will be useful,
 *     but WITHOUT ANY WARRANTY; without even the implied warranty of
 *     MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *     GNU General Public License for more details.
 *
 *     You should have received a copy of the GNU General Public License
 *     along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "vfsfile.h"
#include <cstring>
#include <utility>
#include <unistd.h>

libretrodroid::VFSFile::VFSFile(std::string path, const int fd, int64_t offset, int64_t length)
    : virtualPath(std::move(path))
    , fd(new FDWrapper(fd))
    , offset(offset)
    , length(length)
{ }

const std::string &libretrodroid::VFSFile::getFileName() const {
    return virtualPath;
}

int libretrodroid::VFSFile::getFD() const {
    return fd->getFD();
}

int64_t libretrodroid::VFSFile::getOffset() const {
    return offset;
}

int64_t libretrodroid::VFSFile::getLength() const {
    return length;
}

bool libretrodroid::VFSFile::isWhole() const {
    return offset == 0 && length == NO_LENGTH;
}
