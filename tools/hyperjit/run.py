"""Run one isolated benchmark session or the native Dhrystone control."""
import argparse
import csv
import hashlib
import json
import re
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import time
import ctypes
import msvcrt


# Bound all host waits and fail when the measured process stops early.
def wait_for( marker, process, timeout = 180 ):
    deadline = time.perf_counter( ) + timeout
    while not marker.exists( ):
        if process.poll( ) is not None or time.perf_counter( ) > deadline or (marker.parent / "finished").exists( ):
            if not marker.exists( ):
                raise RuntimeError( f"Missing {marker}" )
            break
        time.sleep( 0.002 )
    return time.perf_counter( )


# Record the launch configuration and validate the session before sending quit.
def shutdown( process, ipc, description, out ):
    for pipe in os.listdir( "\\\\.\\pipe\\" ):
        if not pipe.startswith( "WinUAE" ):
            continue
        env = dict( os.environ, AMIGA_IPC_PIPE = pipe )
        cmd = [sys.executable, str( ipc )]
        cfg = [ "CFG " + key for key in (
            "config_description", "cpu_model", "cpu_speed", "cachesize", "compfpu",
            "cpu_cycle_exact", "cpu_memory_cycle_exact", "cpu_24bit_addressing",
            "cpu_compatible", "mmu_model", "cpu_thread", "z3mem_size" ) ]
        check = subprocess.run( cmd + cfg[:1], env = env, capture_output = True, text = True )
        if description not in check.stdout.splitlines( ):
            continue
        active = subprocess.check_output( cmd + cfg, env = env, text = True )
        (out / "active.txt").write_text( active )
        if description not in active.splitlines( ) or process.poll( ) is not None:
            break
        subprocess.run( cmd + ["IPC_QUIT"], env = env, check = True )
        process.wait( timeout = 30 )
        return
    raise RuntimeError( "Private profile not confirmed, leaving emulator alone" )


# Verify the state digest and convert the guest EClock samples to pairs per second.
def byte_results( out, check_only ):
    lines = (out / "scores.csv").read_text( ).splitlines( )
    if not lines or not re.fullmatch( r"PASS 640 [0-9a-fA-F]{8}", lines[0] ):
        raise RuntimeError( f"Byte test failed: {lines[:2]}" )
    if check_only:
        return dict( check = lines[0] )
    elapsed = []
    for index, line in enumerate( lines[1:], 1 ):
        label, number, runs, ticks, hz = line.split( )
        if label != "RUN" or int( number ) != index or int( runs ) != 400000 or min( int( ticks ), int( hz ) ) <= 0:
            raise RuntimeError( f"Invalid sample: {line}" )
        elapsed.append( int( ticks ) / int( hz ) )
    if len( elapsed ) != 7:
        raise RuntimeError( "Missing byte samples" )
    scores = [400000 / seconds for seconds in elapsed]
    return dict( check = lines[0], timed_seconds = sum( elapsed ), unit = "pairs/s",
                 median = statistics.median( scores ), low = min( scores ), high = max( scores ) )


# Run a single boot with a private copy of DH0 or a native control.
def run( args ):
    root = args.root.resolve( )
    out = root / args.name
    out.mkdir( )
    native = args.mode == "native"
    env = os.environ.copy( )
    env.pop( "WINUAE_HYPERJIT_CSV", None )
    env.pop( "WINUAE_HYPERJIT_WINDOW", None )
    env.pop( "WINUAE_HYPERJIT_SAMPLE", None )
    env.pop( "WINUAE_HYPERJIT_COPY", None )
    env.pop( "WINUAE_HYPERJIT_VERIFY", None )
    schedule = None
    if args.pair and args.mode == "off":
        order = "100110" if args.reverse else "011001"
        schedule = "00" + order
        if args.pair == "ab":
            schedule = "2" + schedule[1:].replace( "1", "2" )
        if args.pair == "verify":
            schedule = "22222222"
            env["WINUAE_HYPERJIT_VERIFY"] = "1"
        env["WINUAE_HYPERJIT_COPY"] = schedule
    exe = root / "host/Dhry.exe"
    byte_test = args.workload == "bytes"
    guest = root / ("guest21" if args.pair else "guest") / ("ByteLoops" if byte_test else "Dhry")
    if args.edges:
        guest = root / "guest21/ByteEdges"
    timed = not args.interpreter and not args.edges
    work = out
    if native:
        command = [str( exe )]
    else:
        dh0 = root / "dh0"
        work = dh0 / args.name
        work.mkdir( )
        shutil.copyfile( guest, work / guest.name )
        desc = "HyperJIT " + os.urandom( 8 ).hex( )
        settings = dict( config_description = desc, cpu_model = "68060", fpu_model = "68060",
            cachesize = "16384", cpu_speed = "max", cpu_compatible = "false",
            cpu_data_cache = "false", cpu_cycle_exact = "false", cpu_memory_cycle_exact = "false",
            cycle_exact = "false", blitter_cycle_exact = "false", cpu_24bit_addressing = "false",
            cpu_thread = "false", compfpu = "true", sound_output = "none", use_gui = "no" )
        if args.interpreter:
            settings.update( cachesize = "0", compfpu = "false" )
        base = args.config.read_text( ).splitlines( )
        lines = [line for line in base if line.partition( "=" )[0] not in settings
                 and not line.startswith( ("filesystem", "uaehf", "hardfile", "mmu_model", "cpu_frequency", "cpu_multiplier") )]
        lines.extend( f"{key}={value}" for key, value in settings.items( ) )
        lines.extend( [f"filesystem2=rw,DH0:Workbench:{dh0},0", f"uaehf0=dir,rw,DH0:Workbench:{dh0},0"] )
        cfg = out / "run.uae"
        cfg.write_text( "\n".join( lines ) + "\n", encoding = "ascii" )
        suffix = " time" if byte_test and timed else ""
        script = [ "FailAt 21", "Wait 3", "Stack 1048576", f"CD SYS:{args.name}",
                   f"SYS:{args.name}/{guest.name}{suffix} >scores.csv", "Echo done >finished" ]
        (dh0 / "S/Developer-Autorun").write_bytes( ("\n".join( script ) + "\n").encode( "ascii" ) )
        exe = root / ("baseline" if args.mode == "baseline" else args.profile_dir) / "winuae64.exe"
        shutil.copyfile( exe, out / "winuae64.exe" )
        (out / "winuae.ini").write_text( "[WinUAE]\nQuickStart=0\nRelativePaths=1\nBeta_Just_Shut_Up=68010\n" )
        if args.mode == "profile":
            env["WINUAE_HYPERJIT_CSV"] = str( out / "hot.csv" )
            if args.window:
                env["WINUAE_HYPERJIT_WINDOW"] = str( work )
                if args.window == "sample":
                    env["WINUAE_HYPERJIT_SAMPLE"] = "1"
        command = [str( out / "winuae64.exe" ), "-f", str( cfg ), "-s", "win32.start_iconified=true", "-logfile" ]
    info = subprocess.STARTUPINFO( )
    info.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    info.wShowWindow = 0
    start = time.perf_counter( )
    with (out / "stdout.log").open( "w" ) as log:
        proc = subprocess.Popen( command, cwd = out, env = env, startupinfo = info, stdout = log, stderr = log )
        try:
            if not ctypes.windll.kernel32.SetProcessAffinityMask( ctypes.c_void_p( int( proc._handle ) ), ctypes.c_size_t( 1 << args.core ) ):
                raise RuntimeError( "Affinity failed" )
            if timed:
                warm = wait_for( work / "warm.done", proc )
                end = wait_for( work / "timed.done", proc )
            if native:
                if proc.wait( timeout = 10 ):
                    raise RuntimeError( "Invalid state" )
            else:
                wait_for( work / "finished", proc )
                shutil.copyfile( work / "scores.csv", out / "scores.csv" )
        finally:
            if not native and proc.poll( ) is None:
                shutdown( proc, args.ipc, desc, out )
    if native:
        shutil.copyfile( out / "stdout.log", out / "scores.csv" )
    if not native:
        active = (out / "active.txt").read_text( ).splitlines( )
        for key in ("cpu_model", "cpu_speed", "cachesize", "compfpu", "cpu_cycle_exact",
                    "cpu_memory_cycle_exact", "cpu_24bit_addressing", "cpu_compatible", "cpu_thread"):
            if not any( line.strip( ) == f"CFG {key} => 200" and value.strip( ) == settings[key]
                        for line, value in zip( active, active[1:] ) ):
                raise RuntimeError( f"Unexpected active {key}" )
    if args.mode == "profile":
        with (out / "hot.csv").open( ) as f:
            total = next( csv.DictReader( f ) )
        if total["pc"] != (args.window or "total") or not int( total["entries"] ) or int( total["skipped"] ):
            raise RuntimeError( "Missing or incomplete profile" )
        if args.window and abs( float( total["seconds"] ) - (end-warm) ) > 0.1:
            raise RuntimeError( "Marker intervals disagree" )
    result = dict( mode = args.mode, core = args.core, workload = args.workload, interpreter = args.interpreter,
        sha256 = {p.name: hashlib.sha256( p.read_bytes( ) ).hexdigest( ) for p in ([exe] if native else [exe, guest, cfg])} )
    if args.window:
        result.update( window = args.window, window_seconds = float( total["seconds"] ) )
    if schedule:
        log = (out / "winuaelog.txt").read_text( errors = "replace" )
        switches = re.findall( r"HJ21 batch=(\d) path=(\d)", log )
        sizes = re.findall( r"HJ21 copy prefix=(\d+) cycles=(\d+)", log )
        if args.edges:
            schedule = schedule[:1]
        if switches != [(str( i ), path) for i, path in enumerate( schedule )] or not sizes:
            raise RuntimeError( f"Missing copy translation or switches {sizes} {switches}" )
        result.update( pair = args.pair, schedule = schedule, prefixes = sizes )
        if args.pair == "verify":
            trace = (out / "stdout.log").read_text( errors = "replace" )
            hit = re.search( r"HJ21 verified=(\d+) expired=(\d+) rejected=(\d+)", trace )
            if not hit or not int( hit[1] ) or not int( hit[2] ):
                raise RuntimeError( "Missing copy or countdown verification" )
            result.update( visits = int( hit[1] ), expiries = int( hit[2] ), rejections = int( hit[3] ) )
    if timed:
        result.update( startup_and_warm = warm - start, host_seconds = end - warm )
    if byte_test:
        result.update( byte_results( out, not timed ) )
        if args.edges:
            lines = (out / "scores.csv").read_text( ).splitlines( )
            edge = re.fullmatch( r"EDGES 96 64 (\d+) (\d+)", lines[1] ) if len( lines ) == 2 else None
            if not edge or not 0 < int( edge[1] ) <= min( 64, int( edge[2] ) ):
                raise RuntimeError( f"Invalid interrupt or cache check {lines}" )
            result.update( interrupted_calls = int( edge[1] ), interrupts = int( edge[2] ) )
        if args.reference:
            ref = json.loads( (root / args.reference / "result.json").read_text( ) )
            if not ref["interpreter"] or ref["sha256"][guest.name] != result["sha256"][guest.name] or ref["check"] != result["check"]:
                raise RuntimeError( "Interpreter result or executable differs" )
    else:
        with (out / "scores.csv").open( ) as f:
            rows = list( csv.DictReader( f ) )
        if len( rows ) != 7 or [int( row["run"] ) for row in rows] != list( range( 1, 8 ) ):
            raise RuntimeError( "Missing validated samples" )
        for row in rows:
            expected = 80000000 if native else 8000000
            if int( row["iterations"] ) != expected or abs( expected / float( row["seconds"] ) / 1757 - float( row["dmips"] ) ) > 0.1:
                raise RuntimeError( "Inconsistent benchmark output" )
        scores = [float( row["dmips"] ) for row in rows]
        result.update( timed_seconds = sum( float( r["seconds"] ) for r in rows ), unit = "DMIPS",
            median = statistics.median( scores ), low = min( scores ), high = max( scores ) )
    (out / "result.json").write_text( json.dumps( result, indent = 2 ) )
    print( result, flush = True )


if __name__ == "__main__":
    parser = argparse.ArgumentParser( )
    parser.add_argument( "root", type = Path )
    parser.add_argument( "mode", choices = ("native", "baseline", "off", "profile") )
    parser.add_argument( "name" )
    parser.add_argument( "--core", type = int, default = 2 )
    parser.add_argument( "--workload", choices = ("dhry", "bytes"), default = "dhry" )
    parser.add_argument( "--interpreter", action = "store_true" )
    parser.add_argument( "--reference", help = "Interpreter run name for byte-loop verification" )
    parser.add_argument( "--profile-dir", default = "profile" )
    parser.add_argument( "--window", choices = ("sample", "traffic") )
    parser.add_argument( "--pair", choices = ("aa", "ab", "verify", "reference") )
    parser.add_argument( "--reverse", action = "store_true" )
    parser.add_argument( "--edges", action = "store_true" )
    parser.add_argument( "--ipc", type = Path, default = Path( "C:/Ami/tools/uae-ipc.py" ) )
    parser.add_argument( "--config", type = Path, default = Path( "C:/Ami/dev/sdl-fork-machine/SDL-Fork.uae" ) )
    options = parser.parse_args( )
    if options.edges and (options.workload != "bytes" or options.pair not in ("reference", "verify")):
        parser.error( "Edge checks require --workload bytes with --pair reference or verify" )
    if options.pair and options.mode != ("baseline" if options.pair == "reference" else "off"):
        parser.error( "Use baseline for reference or off for unprofiled copy experiments" )
    if options.window and options.mode != "profile":
        parser.error( "--window requires profile mode" )
    if options.workload == "bytes" and options.mode == "native":
        parser.error( "The byte loops require a 68k guest" )
    if options.interpreter and (options.mode != "baseline" or options.workload != "bytes"):
        parser.error( "Use baseline --workload bytes with --interpreter" )
    if options.reference and (options.workload != "bytes" or options.interpreter):
        parser.error( "Provide a reference only for JIT byte-loop runs" )
    if not options.name.isascii( ) or not options.name.isalnum( ):
        parser.error( "Use a fresh alphanumeric run name" )
    with (options.root / "run.lock").open( "a+b" ) as lock:
        lock.seek( 0 )
        msvcrt.locking( lock.fileno( ), msvcrt.LK_NBLCK, 1 )
        run( options )
