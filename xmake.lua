add_rules("mode.debug", "mode.release")

set_languages("c++17")

target("xsave-area-probe")
    set_kind("binary")
    add_files("src/probe.cpp")
    add_cxflags("-mxsave")

target("xsave-rewriter")
    local pin_dir = "/opt/intel-sde/pinkit"
    local libarch = "intel64"
    local sde_lib_dir = pin_dir .. "/" .. libarch
    local sde_extras_dir = pin_dir .. "/extras"
    local sde_source_dir = pin_dir .. "/source"

    -- 1. 对应官方命令: g++ -shared ...
    set_kind("shared")

    -- 2. 对应官方命令: -O3
    set_optimize("fastest")

    set_strip("none")

    -- 源代码
    on_load(function (target)
        table.insert(target:objectfiles(), 1, sde_lib_dir .. "/runtime/pincrt/crtbeginS.o")
        table.insert(target:objectfiles(), sde_lib_dir .. "/runtime/pincrt/crtendS.o")
    end)
    add_files("src/rewrite.cpp")

    -- 3. Include 路径 (严格区分 -I 和 -isystem)
    -- 普通 Includes (-I)
    add_includedirs(pin_dir .. "/sde-example/include")
    add_includedirs(sde_source_dir .. "/include/pin")
    add_includedirs(sde_source_dir .. "/include/pin/gen")
    add_includedirs(sde_extras_dir .. "/components/include")
    add_includedirs(sde_extras_dir .. "/xed-" .. libarch .. "/include/xed")
    add_includedirs(sde_source_dir .. "/tools/Utils")
    add_includedirs(sde_source_dir .. "/tools/InstLib")
    add_includedirs(pin_dir .. "/pinplay/include")

    -- 系统 Includes (-isystem)
    add_sysincludedirs(sde_extras_dir .. "/cxx/include")
    add_sysincludedirs(sde_extras_dir .. "/crt/include")
    add_sysincludedirs(sde_extras_dir .. "/crt/include/arch-x86_64")
    add_sysincludedirs(sde_extras_dir .. "/crt/include/kernel/uapi")
    add_sysincludedirs(sde_extras_dir .. "/crt/include/kernel/uapi/asm-x86")

    -- 4. 编译定义 (-D)
    add_defines(
        "_LIBCPP_DISABLE_AVAILABILITY",
        "PIN_CRT=1",
        "TARGET_IA32E", "HOST_IA32E",
        "TARGET_LINUX",
        "SDE_INIT",
        "PINPLAY"
    )

    -- 5. 编译 Flags (严格匹配)
    add_cxxflags(
        "-Wall", "-Wno-unknown-pragmas",
        "-fno-stack-protector",
        "-fno-exceptions",
        "-funwind-tables", "-fasynchronous-unwind-tables",
        "-fno-rtti",
        "-fabi-version=2",
        "-faligned-new",
        "-fomit-frame-pointer",
        "-fno-strict-aliasing",
        "-Wno-dangling-pointer"
    )
    -- 注意: xmake 对 shared target 会自动添加 -fPIC，无需手动添加

    -- 6. 链接设置 (最复杂的部分)
    
    -- 禁用标准库链接，完全接管
    add_shflags("-nostdlib", {force = true})
    
    -- 链接器通用 Flags
    add_shflags("-Wl,--hash-style=sysv", "-Wl,-Bsymbolic", "-fabi-version=2")
    add_shflags("-Wl,--version-script=" .. sde_source_dir .. "/include/pin/pintool.ver")

    -- 库搜索路径 (-L)
    add_linkdirs(sde_lib_dir .. "/runtime/pincrt")
    add_linkdirs(sde_lib_dir .. "/lib")
    add_linkdirs(sde_extras_dir .. "/xed-" .. libarch .. "/lib")
    add_linkdirs(pin_dir .. "/sde-example/lib/" .. libarch)
    add_linkdirs(pin_dir .. "/pinplay/" .. libarch)

    add_links(
        "pinplay", "sde", 
        "pinplay", "sde", -- 官方命令中确实重复了，保留以防万一
        "bz2", "zlib", "pin", "xed",
        {force = true}
    )
    
    add_links(
        "pindwarf", "dwarf", 
        "dl-dynamic", 
        "c++", "c++abi", 
        "m-dynamic", "c-dynamic", "unwind-dynamic",
        {force = true}
    )
--
-- If you want to known more usage about xmake, please see https://xmake.io
--
-- ## FAQ
--
-- You can enter the project directory firstly before building project.
--
--   $ cd projectdir
--
-- 1. How to build project?
--
--   $ xmake
--
-- 2. How to configure project?
--
--   $ xmake f -p [macosx|linux|iphoneos ..] -a [x86_64|i386|arm64 ..] -m [debug|release]
--
-- 3. Where is the build output directory?
--
--   The default output directory is `./build` and you can configure the output directory.
--
--   $ xmake f -o outputdir
--   $ xmake
--
-- 4. How to run and debug target after building project?
--
--   $ xmake run [targetname]
--   $ xmake run -d [targetname]
--
-- 5. How to install target to the system directory or other output directory?
--
--   $ xmake install
--   $ xmake install -o installdir
--
-- 6. Add some frequently-used compilation flags in xmake.lua
--
-- @code
--    -- add debug and release modes
--    add_rules("mode.debug", "mode.release")
--
--    -- add macro definition
--    add_defines("NDEBUG", "_GNU_SOURCE=1")
--
--    -- set warning all as error
--    set_warnings("all", "error")
--
--    -- set language: c99, c++11
--    set_languages("c99", "c++11")
--
--    -- set optimization: none, faster, fastest, smallest
--    set_optimize("fastest")
--
--    -- add include search directories
--    add_includedirs("/usr/include", "/usr/local/include")
--
--    -- add link libraries and search directories
--    add_links("tbox")
--    add_linkdirs("/usr/local/lib", "/usr/lib")
--
--    -- add system link libraries
--    add_syslinks("z", "pthread")
--
--    -- add compilation and link flags
--    add_cxflags("-stdnolib", "-fno-strict-aliasing")
--    add_ldflags("-L/usr/local/lib", "-lpthread", {force = true})
--
-- @endcode
--

