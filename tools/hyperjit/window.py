"""Reduce local marker-scoped WinUAE files to address-free tables."""
import argparse
from bisect import bisect_right
from collections import Counter
import csv
import hashlib
import json
import math
from pathlib import Path
import re
import statistics

SITES = {
    "121910c166fa": ("copy", 0, 6),
    "121910186714": ("compare_load", 6, 26),
    "121910186704": ("compare_load", 6, 10),
    "b20067f6": ("compare_branch", -6, 4),
}
GROUPS = "copy compare_load compare_branch other_body stub cache_other gate helper interpreter scheduler compiler other_image external".split( )


# Parse local CSV fields, preserving opcode prefixes and mode names.
def records( path ):
    with path.open( ) as f:
        for row in csv.DictReader( f ):
            yield {k: v if k.endswith( "_hex" ) or not v.isdecimal( ) else int( v ) for k, v in row.items( )}


# Match both the guest bytes and the two edges regardless of load address.
def site( block ):
    match = SITES.get( block["guest_hex"] )
    if match:
        name, first, second = match
        if block["target1"] == block["pc"] + first and block["target2"] == block["pc"] + second:
            return name
    return "other_body"


# Read x64 MSVC linker symbols once and keep code addresses relative to the image.
def symbols( path ):
    text = path.read_text( errors = "replace" )
    base = int( re.search( r"Preferred load address is ([\da-fA-F]+)", text )[1], 16 )
    pattern = r"^ 0001:([\da-fA-F]+) +(\S+) +([\da-fA-F]+) f +(\S+)"
    rows = sorted( (int( addr, 16 ) - base, sym.lstrip( "?" ).split( "@" )[0], obj, int( off, 16 ))
                   for off, sym, addr, obj in re.findall( pattern, text, re.M ) )
    start = rows[0][0] - rows[0][3]
    sections = re.findall( r"^ 0001:([\da-fA-F]+) +([\da-fA-F]+)H +\S+ +CODE", text, re.M )
    limit = start + max( int( off, 16 ) + int( size, 16 ) for off, size in sections )
    anchor = next( rva for rva, name, _, _ in rows if name == "build_comp" )
    return rows, [row[0] for row in rows], limit, anchor


# Use the nearest preceding function in the code section. Keep ambiguous costs separate.
def classify( name, obj ):
    if obj.startswith( "cpuemu" ) or name in ("execute_normal", "exec_nostats"):
        return "interpreter"
    if obj in ("custom.obj", "events.obj", "cia.obj", "disk.obj", "audio.obj") or name.startswith(
            ("do_cycles", "check_uae_int", "hsync", "vsync", "do_specialties") ):
        return "scheduler"
    if obj in ("newcpu_common.obj", "memory.obj", "fpp.obj", "posixemu.obj") or name.startswith(
            ("MakeSR", "MakeFromSR", "Exception", "m68k_") ):
        return "helper"
    if obj.startswith( ("compemu", "gencomp", "codegen") ):
        return "compiler"
    return "other_image"


# Attribute a sample only to an already generated, non-overlapping translation.
def sample( path, meta, blocks, table ):
    rows, rvas, limit, anchor = table
    log = (path / "winuaelog.txt").read_text( errors = "replace" )
    if int( re.search( r"&build_comp = ([\da-fA-F]+)", log )[1], 16 ) != meta["module"] + anchor:
        raise ValueError( "Linker map does not match the running executable" )
    addresses = []
    end = meta["cache"]
    for i, b in enumerate( blocks ):
        if i != b["id"] or b["address"] < end or not 0 < b["size"] <= b["span"]:
            raise ValueError( "Cache reuse or incomplete translation map" )
        addresses.append( b["address"] )
        end = b["address"] + b["span"]
    if end > meta["cache"] + meta["capacity"]:
        raise ValueError( "Translation outside the recorded cache" )
    counts = Counter( )
    for row in records( path / "hot.csv.samples" ):
        ip = row["rip"]
        if 0 <= ip - meta["cache"] < meta["capacity"]:
            key = "cache_other"
            i = bisect_right( addresses, ip, 0, row["used"] ) - 1
            if i >= 0 and ip - addresses[i] < blocks[i]["span"]:
                key = site( blocks[i] ) if ip - addresses[i] < blocks[i]["size"] else "stub"
        elif 0 <= ip - meta["gate"] < meta["gate_size"]:
            key = "gate"
        else:
            offset = ip - meta["module"]
            i = bisect_right( rvas, offset ) - 1
            key = classify( *rows[i][1:3] ) if i >= 0 and offset < limit else "external"
        counts[key] += 1
    if sum( counts.values( ) ) != meta["entries"] or not all( counts[k] for k in GROUPS[:3] ):
        raise ValueError( "Missing samples or loop identities" )
    return dict( samples = meta["entries"], **{k: counts[k] for k in GROUPS} )


# Decode only the complete three-instruction loop. Reject any unexpected control flow.
def traffic( meta, blocks ):
    import capstone as cs
    from capstone.x86_const import X86_OP_MEM, X86_REG_RIP

    if sum( b["entries"] for b in blocks ) != meta["entries"]:
        raise ValueError( "Missing traffic records" )
    b, = (b for b in blocks if site( b ) == "copy")
    n, first = b["entries"], b["first"]
    second = n - first
    if not (0 <= b["stop1"] <= first and 0 <= b["stop2"] <= second and 0 <= b["dispatch"] <= n):
        raise ValueError( "Edge counts disagree" )
    if b["bank"] or b["fallback"] or len( b["x64_hex"] ) != 2 * b["size"]:
        raise ValueError( "Unsupported copy path" )
    reads = Counter( )
    writes = Counter( )
    decoder = cs.Cs( cs.CS_ARCH_X86, cs.CS_MODE_64 )
    decoder.detail = True
    weight = n
    jumps = []
    end = 0
    for ins in decoder.disasm( bytes.fromhex( b["x64_hex"] ), b["address"] ):
        offset = ins.address - b["address"]
        end = offset + ins.size
        if offset == b["split1"]:
            weight = first
        if offset == b["split2"]:
            weight = second
        if ins.group( cs.CS_GRP_JUMP ):
            jumps.append( ins.mnemonic )
            if ins.mnemonic == "je" and (end != b["split1"] or ins.operands[0].imm != b["address"] + b["split2"]):
                raise ValueError( "Invalid conditional split" )
            if ins.mnemonic == "jns":
                weight = b["stop1"] if offset < b["split2"] else b["stop2"]
            if ins.mnemonic == "jmp":
                weight = 0
        for operand in ins.operands:
            if operand.type != X86_OP_MEM or operand.mem.base != X86_REG_RIP:
                continue
            address = ins.address + ins.size + operand.mem.disp
            field, = (key for key in ("A0", "A1", "D1", "PC", "CCR", "X", "countdown")
                      if 0 <= address - meta[key] < (8 if key == "PC" else 4))
            # Capstone 5.0.6 labels SETO m8 as a read. Its only operand is the destination.
            access = cs.CS_AC_WRITE if ins.mnemonic == "seto" else operand.access
            if access & cs.CS_AC_READ:
                reads[field] += weight
            if access & cs.CS_AC_WRITE:
                writes[field] += weight
    if end != b["size"] or jumps != ["je", "jns", "jmp", "jns", "jmp"]:
        raise ValueError( "Unrecognised x64 body" )
    expected = Counter( A0 = n, A1 = n, D1 = n, countdown = n )
    if reads != expected or writes != expected + Counter( CCR = 2 * n, PC = b["stop1"] + b["stop2"] ):
        raise ValueError( f"Unexpected register accesses {reads} {writes}" )
    report = dict( entries = n, dispatch = b["dispatch"], direct = n - b["dispatch"],
                   self_link = first - b["stop1"], self_stop = b["stop1"],
                   exit_link = second - b["stop2"], exit_stop = b["stop2"] )
    for field in ("A0", "A1", "D1", "PC", "CCR", "X"):
        report[field + "_loads"] = reads[field]
        report[field + "_stores"] = writes[field]
    return report


# Recheck the score series and the boot identity before pooling measurements.
def verify( path, result, identities ):
    guest = "Dhry" if result["workload"] == "dhry" else "ByteLoops"
    hashes = result["sha256"]
    for key, file in (("run.uae", path / "run.uae"), ("winuae64.exe", path / "winuae64.exe"),
                      (guest, path.parent / "dh0" / path.name / guest)):
        if hashlib.sha256( file.read_bytes( ) ).hexdigest( ) != hashes[key]:
            raise ValueError( f"Changed file {file}" )
    config = (path / "run.uae").read_text( ).splitlines( )
    settings = [line for line in config if not line.startswith( "config_description=" )]
    kind = "baseline" if result["mode"] == "baseline" else "analysis"
    for key, value in (("config", settings), ("core", result["core"]), (kind, hashes["winuae64.exe"]),
                       (guest, hashes[guest])):
        if identities.setdefault( key, value ) != value:
            raise ValueError( f"Mixed {key} in {path.name}" )
    lines = (path / "scores.csv").read_text( ).splitlines( )
    if guest == "Dhry":
        scores = [float( row["dmips"] ) for row in csv.DictReader( lines )]
    else:
        if lines[0] != result["check"] or lines[0] != "PASS 640 9ef5c9a1":
            raise ValueError( "Byte-loop reference mismatch" )
        scores = []
        for line in lines[1:]:
            _, _, pairs, ticks, rate = line.split( )
            scores.append( int( pairs ) * int( rate ) / int( ticks ) )
    if len( scores ) != 7 or not math.isclose( statistics.median( scores ), result["median"] ):
        raise ValueError( "Incomplete or inconsistent scores" )
    return {f"score_{i}": round( score, 2 ) for i, score in enumerate( scores, 1 )}


# Reduce a validated session, retaining the control runs in the timing table.
def reduce_run( path, table, identities ):
    result = json.loads( (path / "result.json").read_text( ) )
    mode = result.get( "window", result["mode"] )
    timing = dict( session = path.name, workload = result["workload"], mode = mode, core = result["core"],
                   seconds = round( result["host_seconds"], 6 ), median = round( result["median"], 2 ),
                   unit = result["unit"], check = result.get( "check", "" ) )
    timing.update( verify( path, result, identities ) )
    if mode not in ("sample", "traffic"):
        return timing, None
    meta, = records( path / "hot.csv" )
    if meta["pc"] != mode or meta["skipped"] or abs( float( meta["seconds"] ) - result["host_seconds"] ) > 0.1:
        raise ValueError( "Incomplete window" )
    blocks = list( records( path / "hot.csv.blocks" ) )
    detail = sample( path, meta, blocks, table ) if mode == "sample" else traffic( meta, blocks )
    return timing, dict( session = path.name, seconds = meta["seconds"], **detail )


# Validate the whole batch before writing any table.
def main( ):
    parser = argparse.ArgumentParser( )
    parser.add_argument( "root", type = Path )
    parser.add_argument( "output", type = Path )
    parser.add_argument( "sessions", nargs = "+" )
    parser.add_argument( "--map", type = Path )
    args = parser.parse_args( )
    table = symbols( args.map or args.root / "scoped.map" )
    tables = {"timing": [], "sample": [], "traffic": []}
    identities = { }
    if len( set( args.sessions ) ) != len( args.sessions ):
        parser.error( "Each session must appear once" )
    for session in args.sessions:
        timing, detail = reduce_run( args.root / session, table, identities )
        tables["timing"].append( timing )
        if detail:
            tables[timing["mode"]].append( detail )
    args.output.mkdir( parents = True, exist_ok = True )
    for name, rows in tables.items( ):
        if rows:
            with (args.output / f"window-{name}.csv").open( "w", newline = "" ) as out:
                writer = csv.DictWriter( out, fieldnames = list( rows[0] ), lineterminator = "\n" )
                writer.writeheader( )
                writer.writerows( rows )


if __name__ == "__main__":
    main( )
