// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "infra/io/AtomicFileWriter.h"

namespace core::common {

// Layering facade exposing infra::io stateless atomic file writers along the ui -> core -> infra DAG.
using ::infra::io::AtomicWriteError;
using ::infra::io::writeBytesAtomic;
using ::infra::io::writeLinesAtomic;

} // namespace core::common
