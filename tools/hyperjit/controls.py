"""Interleaved A/A boots with identical Release binaries on one Windows processor group."""
import argparse
import ctypes as c
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import time


# Find the logical processor sharing this physical core on a single-group x64 host.
def sibling( core ):
    class Record( c.Structure ):
        _fields_ = [("mask", c.c_uint64), ("relation", c.c_uint32), ("data", c.c_uint64 * 2)]

    length = c.c_uint32( )
    query = c.windll.kernel32.GetLogicalProcessorInformation
    query( None, c.byref( length ) )
    records = (Record * (length.value // c.sizeof( Record )))( )
    if not query( records, c.byref( length ) ):
        raise c.WinError( )
    for rec in records:
        if rec.relation == 0 and rec.mask & (1 << core):
            other = rec.mask ^ (1 << core)
            return other.bit_length( ) - 1 if other.bit_count( ) == 1 else None
    raise ValueError( "Logical CPU not found" )


# Read a rate or frequency from a primed PDH query. Missing data stays missing.
def value( counter ):
    class Reading( c.Structure ):
        _fields_ = [("status", c.c_uint32), ("number", c.c_double)]

    result = Reading( )
    if not counter or c.windll.pdh.PdhGetFormattedCounterValue( counter, 0x8200, None, c.byref( result ) ):
        return None
    if result.status in (0, 1) and math.isfinite( result.number ):
        return round( result.number, 2 )


# Sample the active CPU and its sibling while a separate runner validates the guest.
def monitor( args, name, peer ):
    pdh = c.windll.pdh
    query = c.c_void_p( )
    if pdh.PdhOpenQueryW( None, 0, c.byref( query ) ):
        raise RuntimeError( "Cannot open PDH query" )
    paths = dict( mhz = (args.core, "Processor Frequency"),
                  performance_pct = (args.core, "% Processor Performance"),
                  busy_pct = (args.core, "% Processor Time"),
                  sibling_pct = (peer, "% Processor Time") )
    counters = { }
    samples = []
    work = args.root / "dh0" / name
    try:
        for key, (cpu, metric) in paths.items( ):
            counter = c.c_void_p( )
            path = f"\\Processor Information(0,{cpu})\\{metric}"
            if cpu is None or pdh.PdhAddEnglishCounterW( query, path, 0, c.byref( counter ) ):
                counter = None
            counters[key] = counter
        pdh.PdhCollectQueryData( query )
        command = [sys.executable, "-B", str( Path( __file__ ).with_name( "run.py" ) ),
                   str( args.root ), "baseline", name, "--core", str( args.core )]
        with subprocess.Popen( command, stdout = subprocess.DEVNULL ) as job:
            started = time.perf_counter( )
            ready = False
            while job.poll( ) is None:
                time.sleep( 0.5 )
                if pdh.PdhCollectQueryData( query ):
                    continue
                warm = (work / "warm.done").exists( )
                if ready and warm and not (work / "timed.done").exists( ):
                    row = {k: value( v ) for k, v in counters.items( )}
                    row["elapsed"] = round( time.perf_counter( ) - started, 3 )
                    samples.append( row )
                ready = warm
            if job.returncode:
                raise RuntimeError( f"Failed session {name}" )
    finally:
        pdh.PdhCloseQuery( query )
    return samples


# Store the power policy and AC line state without changing the host configuration.
def power( ):
    state = c.create_string_buffer( 12 )
    ac = state.raw[0] if c.windll.kernel32.GetSystemPowerStatus( state ) else None
    policy = subprocess.check_output( ["powercfg.exe", "/getactivescheme"] )
    guid = re.search( rb"[0-9a-fA-F]{8}-(?:[0-9a-fA-F]{4}-){3}[0-9a-fA-F]{12}", policy )
    return dict( scheme = guid[0].decode( "ascii" ) if guid else None, ac = ac )


# Check the actual run artifacts, ignoring only the one-use IPC description.
def verify( root, name ):
    out = root / name
    result = json.loads( (out / "result.json").read_text( ) )
    config = (out / "run.uae").read_bytes( ).splitlines( )
    normalized = b"\n".join( line for line in config if not line.startswith( b"config_description=" ) )
    identity = [hashlib.sha256( normalized ).hexdigest( )]
    for path in (out / "winuae64.exe", root / "dh0" / name / "Dhry"):
        digest = hashlib.sha256( path.read_bytes( ) ).hexdigest( )
        if digest != result["sha256"][path.name]:
            raise RuntimeError( f"Binary mismatch in {name}" )
        identity.append( digest )
    if (out / "hot.csv").exists( ) or result["mode"] != "baseline":
        raise RuntimeError( "Invalid control" )
    return identity, result


# Alternate labels in both orders. A and B deliberately run the very same binary.
def controls( args ):
    if not args.prefix.isascii( ) or not args.prefix.isalnum( ):
        raise ValueError( "Use an unused alphanumeric prefix" )
    peer = sibling( args.core )
    reference = None
    for index, label in enumerate( "ABBABAAB", 1 ):
        name = f"{args.prefix}{index}{label}"
        before = power( )
        samples = monitor( args, name, peer )
        identity, result = verify( args.root, name )
        report = dict( core = args.core, sibling = peer, before = before, after = power( ),
                       identity = identity, samples = samples )
        (args.root / name / "control.json").write_text( json.dumps( report, indent = 2 ) )
        if reference and reference != identity:
            raise RuntimeError( f"Control changed at {name}" )
        reference = identity
        print( name, result["median"], result["host_seconds"], len( samples ), samples[:1], flush = True )


if __name__ == "__main__":
    parser = argparse.ArgumentParser( )
    parser.add_argument( "root", type = Path )
    parser.add_argument( "prefix" )
    parser.add_argument( "--core", type = int, default = 2 )
    controls( parser.parse_args( ) )
