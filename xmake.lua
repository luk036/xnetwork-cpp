set_languages("c++17")
set_version("1.7.10")

-- Termux/Android: xmake may resolve system fmt/spdlog/abseil whose include
-- dir is $PREFIX/include. Added as `-isystem`, that dir shadows libc++'s
-- C wrappers (<string.h>, <math.h>, ...). Treat external package headers as
-- normal `-I` so the compiler keeps its own libc++ search order.
if os.getenv("PREFIX") then
    set_policy("package.include_external_headers", false)
end

-- MSVC has no gcov runtime, so only add the coverage mode where it can work.
if is_plat("windows") then
    add_rules("mode.debug", "mode.release")
else
    add_rules("mode.debug", "mode.release", "mode.coverage")
end

add_requires("doctest", {alias = "doctest"})
add_requires("fmt", {alias = "fmt"})

-- Coverage is gcov-based (GCC/Clang). MSVC has no gcov runtime, so warn instead
-- of silently pretending the build is instrumented.
if is_mode("coverage") and is_plat("windows") then
    print("warning: coverage mode requires GCC/Clang (gcov); MSVC builds will not be instrumented")
end

if is_plat("linux") or is_plat("macosx") then
    set_warnings("all", "error")
    if is_plat("linux") then
        add_cxflags("-Wconversion", {force = true})
        add_syslinks("pthread")
    end
    -- Check if we're on Termux/Android
    local termux_prefix = os.getenv("PREFIX")
    if termux_prefix then
        add_cxflags("-Wno-unused-command-line-argument", {force = true})
        add_sysincludedirs(termux_prefix .. "/include/c++/v1", {public = true})
    end
elseif is_plat("windows") then
    add_cxflags("/EHsc /utf-8 /W4 /WX /wd4702 /wd4819", {force = true})
end

-- Host-native tuning is opt-in: it makes binaries non-portable and builds
-- non-reproducible, so it is off by default.
if is_mode("release") and has_config("native") then
    if is_plat("windows") then
        add_cxflags("/arch:AVX2", {force = true})
    else
        add_cxflags("-march=native", "-mtune=native", {force = true})
    end
end

-- ---------------------------------------------------------------------------
-- Options (mirror the CMake configuration)
-- ---------------------------------------------------------------------------
option("tests")
    set_default(true)
    set_showmenu(true)
    set_description("Build the doctest suite")

option("native")
    set_default(false)
    set_showmenu(true)
    set_description("Tune release builds for the host CPU")

target("XNetwork")
    set_kind("static")
    add_includedirs("include", {public = true})
    add_includedirs("../py2cpp/include", {public = true})
    add_files("source/*.cpp")
    add_packages("fmt")
    add_headerfiles("include/(xnetwork/**.hpp)", "include/(xnetwork/**.h)")
    add_rules("utils.install.cmake_importfiles")

if has_config("tests") then
    target("test_xnetwork")
        set_kind("binary")
        add_deps("XNetwork")
        add_files("test/source/*.cpp")
        add_packages("doctest", "fmt")
        add_tests("default")
        -- require py2cpp installed

        -- Check if rapidcheck was built by CMake
        local rapidcheck_dir = path.join(os.projectdir(), "build", "_deps", "rapidcheck-src")
        local rapidcheck_lib_dir = path.join(os.projectdir(), "build", "_deps", "rapidcheck-build")
        local rapidcheck_lib = nil

        if is_plat("windows") then
            rapidcheck_lib_dir = path.join(rapidcheck_lib_dir, "Release")
            rapidcheck_lib = path.join(rapidcheck_lib_dir, "rapidcheck.lib")
        else
            rapidcheck_lib = path.join(rapidcheck_lib_dir, "librapidcheck.a")
        end

        if os.isdir(rapidcheck_dir) and os.isfile(rapidcheck_lib) then
            -- Treat rapidcheck as a system include so its headers stay out of
            -- our -Werror/-Wconversion scope.
            add_sysincludedirs(path.join(rapidcheck_dir, "include"))
            add_linkdirs(rapidcheck_lib_dir)
            add_links("rapidcheck")
            add_defines("RAPIDCHECK_H")
        end
end
