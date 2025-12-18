#!/usr/bin/env python3

import subprocess
import sys
import os
import shutil

SDE_PATH = "intel-sde"
SDE_ARCHS = [
    # --- Legacy / Pre-AVX Era ---
    "quark",  # Intel Quark (Pentium ISA, No SSE)
    "p4",     # Pentium 4 (SSE2)
    "p4p",    # Prescott (SSE3)
    "mrm",    # Merom / Core 2 Duo (SSSE3)
    "pnr",    # Penryn (SSE4.1)
    "nhm",    # Nehalem (SSE4.2)
    "wsm",    # Westmere (AES-NI, PCLMUL)

    # --- AVX / AVX2 Era ---
    "snb",    # Sandy Bridge (AVX)
    "ivb",    # Ivy Bridge (AVX, F16C, RDRAND)
    "hsw",    # Haswell (AVX2, FMA3, BMI1/2)
    "bdw",    # Broadwell (ADX, RDSEED)
    "skl",    # Skylake Client (SGX, MPX)
    
    # --- Atom (Low Power) Line ---
    "slt",    # Saltwell (32-bit Atom)
    "slm",    # Silvermont (SSE4.2)
    "glm",    # Goldmont (SHA)
    "glp",    # Goldmont Plus (Gemini Lake)
    "tnt",    # Tremont (GFNI, CLDEMOTE)
    "snr",    # Snow Ridge (Tremont Server)

    # --- AVX-512 Era (Server & Mobile) ---
    "skx",    # Skylake Server (AVX-512 F, CD, VL, BW, DQ)
    "cnl",    # Cannon Lake (AVX-512 IFMA, VBMI)
    "icl",    # Ice Lake Client (AVX-512 VBITALG, VPOPCNTDQ, VAES)
    "clx",    # Cascade Lake (AVX-512 VNNI)
    "cpx",    # Cooper Lake (AVX-512 BF16)
    "icx",    # Ice Lake Server (Sunny Cove)
    "tgl",    # Tiger Lake (AVX-512 VP2INTERSECT, CET)

    # --- Hybrid Era (P-Core + E-Core) ---
    "adl",    # Alder Lake (AVX2, VNNI, Hybrid Arch)
    "mtl",    # Meteor Lake (AVX2)
    "rpl",    # Raptor Lake (AVX2)
    
    # --- AMX / APX / Future Era ---
    "spr",    # Sapphire Rapids (AMX-BF16/INT8/TILES, FP16)
    "emr",    # Emerald Rapids (AMX enhanced)
    "gnr",    # Granite Rapids (APX, AVX10.1, AMX-FP16)
    "dmr",    # Diamond Rapids (Future)
    
    # --- Modern Atom / E-Core Server ---
    "srf",    # Sierra Forest (AVX-IFMA, AVX-VNNI-INT8, AVX-NE-CONVERT)
    "cwf",    # Clearwater Forest (Darkmont)

    # --- New Client Era ---
    "arl",    # Arrow Lake (AVX-VNNI-INT16)
    "lnl",    # Lunar Lake (Lion Cove/Skymont)
    "ptl",    # Panther Lake
    
    # --- All Features ---
    "future"  # All future features enabled (Chip-check disabled)
]

# ===========================================

def check_sde_exists(path):
    if shutil.which(path) or os.path.isfile(path):
        return True
    return False

def run_test(arch, extra_sde_flags, target_cmd):
    # sde -<arch> [extra_flags] -- <target_executable> <args>
    # e.g. sde -future -t64 path/to.so -- ./program
    sde_args = [SDE_PATH, f"-{arch}"] + extra_sde_flags + ["--"] + target_cmd
    
    print(f"[*] Testing architecture: {arch.upper()} ...", end=" ", flush=True)
    
    try:
        result = subprocess.run(
            sde_args,
            capture_output=True,
            text=True,
            timeout=30
        )
        
        if result.returncode == 0:
            print("✅ PASS")
            return {
                "arch": arch,
                "status": "PASS",
                "output": result.stdout.strip()
            }
        else:
            print(f"❌ FAIL (Return Code: {result.returncode})")
            return {
                "arch": arch,
                "status": "FAIL",
                "error": result.stderr.strip()
            }

    except subprocess.TimeoutExpired:
        print("⏱️ TIMEOUT")
        return {"arch": arch, "status": "TIMEOUT", "error": "Execution timed out."}
    except Exception as e:
        print(f"⚠️ ERROR: {str(e)}")
        return {"arch": arch, "status": "ERROR", "error": str(e)}

def main():
    if len(sys.argv) < 2:
        print("Usage: python sde-probe.py [sde_flags...] -- <path_to_executable> [args...]")
        print("Example 1 (Basic): python sde-probe.py ./my_program argument1")
        print("Example 2 (With Pin Tool): python sde-probe.py -t64 pin-app/obj-intel64/rewrite.so -- ./my_program")
        sys.exit(1)
    
    all_args = sys.argv[1:]
    
    sde_extra_flags = []
    target_command = []
    
    if "--" in all_args:
        split_index = all_args.index("--")
        sde_extra_flags = all_args[:split_index]
        target_command = all_args[split_index+1:]
    else:
        target_command = all_args

    if not target_command:
        print("Error: No target executable specified.")
        sys.exit(1)

    if not check_sde_exists(SDE_PATH):
        print(f"Error: Intel SDE not found at '{SDE_PATH}'.")
        print("Please edit the 'SDE_PATH' variable in the script.")
        sys.exit(1)

    print(f"--- Starting SDE Compatibility Test ---")
    if sde_extra_flags:
        print(f"SDE Flags : {' '.join(sde_extra_flags)}")
    print(f"Target    : {' '.join(target_command)}")
    print("-" * 40)

    results = []

    for arch in SDE_ARCHS:
        res = run_test(arch, sde_extra_flags, target_command)
        results.append(res)

    print("\n" + "="*15 + " Detailed Report " + "="*15)
    for res in results:
        if res['status'] == "FAIL":
            print(f"\n[Architecture: {res['arch'].upper()}]")
            print(f"Status: {res['status']}")
            print(f"Error Log (Stderr):\n{res.get('error', 'No Output')}")
            print("-" * 20)
        elif res['status'] == "PASS":
            print(f"\n[{res['arch'].upper()}] Output:\n{res['output']}")
            pass

if __name__ == "__main__":
    main()