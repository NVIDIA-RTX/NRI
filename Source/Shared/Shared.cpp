// © 2021 NVIDIA Corporation

#include "SharedExternal.h"

#include "HelperInterface.h"
#include "ImguiInterface.h"
#include "LoaderInterface.h"
#include "StreamerInterface.h"
#include "UpscalerInterface.h"

#if (NRI_ENABLE_LOADER_EXTENSION && !defined(_WIN32))
#    include <cerrno>
#    include <ctime>
#    include <fcntl.h>
#    include <sched.h>
#    include <sys/stat.h>
#    include <sys/syscall.h>
#endif

#if NRI_ENABLE_LOADER_EXTENSION
#    include <mutex> // call_once
#endif

#if defined(NRI_HAS_XCB_RANDR)
#    include <X11/Xlib-xcb.h>
#    include <xcb/randr.h>
#    undef None
#    undef Status
#endif

#if defined(__APPLE__)
#    include <TargetConditionals.h>
#    if TARGET_OS_OSX
#        include <CoreGraphics/CoreGraphics.h>
#        include <dlfcn.h>
#        include <objc/message.h>
#        include <objc/runtime.h>
#        include <pthread.h>
#    endif
#endif

#if NRI_ENABLE_METAL_SUPPORT
#    define METALCPP_SYMBOL_VISIBILITY_HIDDEN
#    if NRI_METAL_CPP_PRIVATE_IMPLEMENTATION
#        define MTLFX_PRIVATE_IMPLEMENTATION
#    endif
#    include <MetalFX/MetalFX.hpp> // must precede "using namespace nri"
#endif

using namespace nri;

#include "HelperInterface.hpp"
#include "ImguiInterface.hpp"
#include "LoaderInterface.hpp"
#include "StreamerInterface.hpp"
#include "UpscalerInterface.hpp"

#include "SharedExternal.hpp"
#include "SharedLibrary.hpp"
