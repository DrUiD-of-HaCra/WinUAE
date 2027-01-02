"""Verify the private 2.1 experiments and export paired boot scores."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import re
from statistics import median

from paired_noise import paired
from run import byte_results


# Compare both labels at equivalent positions in a pair of adjacent batches.
def compare( scores, schedule, mode, boot ):
    order = "011001" if boot % 2 else "100110"
    expected = "00" + order if mode == "aa" else "20" + order.replace( "1", "2" )
    if schedule != expected or len( scores ) != 7 or not all( math.isfinite( v ) and v > 0 for v in scores ):
        raise ValueError( "Missing, invalid or mislabelled batches" )
    a = [v for k, v in zip( order, scores[1:] ) if k == "0"]
    b = [v for k, v in zip( order, scores[1:] ) if k == "1"]
    return median( a ), median( b ), paired( scores, boot - 1 )


# Recheck guest output, hashes, active marker schedule and code size.
def read_boot( root, name, load, mode, boot, identities ):
    out = root / name
    result = json.loads( (out / "result.json").read_text( ) )
    if result["mode"] != "off" or result["workload"] != load or result["pair"] != mode or result["interpreter"]:
        raise ValueError( f"Invalid session {name}" )
    guest = "ByteLoops" if load == "bytes" else "Dhry"
    for path in (out / "winuae64.exe", root / "dh0" / name / guest, out / "run.uae"):
        digest = hashlib.sha256( path.read_bytes( ) ).hexdigest( )
        if digest != result["sha256"][path.name]:
            raise ValueError( f"Changed file {path}" )
        if path.name == "run.uae":
            digest = tuple( line for line in path.read_bytes( ).splitlines( )
                            if not line.startswith( b"config_description=" ) )
        if identities.setdefault( path.name, digest ) != digest:
            raise ValueError( f"Different {path.name} in {name}" )
    if result["core"] != 8 or (out / "hot.csv").exists( ):
        raise ValueError( f"Unexpected core or profiling in {name}" )
    log = (out / "winuaelog.txt").read_text( errors = "replace" )
    sizes = [list( x ) for x in re.findall( r"HJ21 copy prefix=(\d+) cycles=(\d+)", log )]
    switches = re.findall( r"HJ21 batch=(\d) path=(\d)", log )
    schedule = result["schedule"]
    if switches != [(str( i ), v) for i, v in enumerate( schedule )] or not sizes or sizes != result["prefixes"]:
        raise ValueError( f"Missing switches or copy translation in {name}" )
    if "HJ21 verified=" in (out / "stdout.log").read_text( errors = "replace" ):
        raise ValueError( "Validation counters present in timing run" )
    if load == "bytes":
        checks = byte_results( out, False )
        if checks["check"] != "PASS 640 9ef5c9a1" or result["check"] != checks["check"]:
            raise ValueError( "Byte-loop digest mismatch" )
        scores = []
        for line in (out / "scores.csv").read_text( ).splitlines( )[1:]:
            _, _, runs, ticks, rate = line.split( )
            scores.append( int( runs ) * int( rate ) / int( ticks ) )
    else:
        scores = []
        with (out / "scores.csv").open( ) as f:
            for i, row in enumerate( csv.DictReader( f ), 1 ):
                score = float( row["dmips"] )
                if int( row["run"] ) != i or int( row["iterations"] ) != 8000000 or not math.isclose(
                        score, 8000000 / float( row["seconds"] ) / 1757, abs_tol = 0.1 ):
                    raise ValueError( "Inconsistent Dhrystone batch" )
                scores.append( score )
    a, b, delta = compare( scores, schedule, mode, boot )
    if not math.isclose( median( scores ), result["median"] ):
        raise ValueError( "Unexpected median" )
    row = dict( session = name, workload = load, mode = mode, order = schedule[2:].replace( "0", "A" )
                .replace( "1", "B" ).replace( "2", "B" ), prefix_bytes = sum( int( x[0] ) for x in sizes ),
                startup_warm_s = round( result["startup_and_warm"], 6 ), host_s = round( result["host_seconds"], 6 ),
                guest_s = round( result["timed_seconds"], 6 ), unit = result["unit"],
                a = round( a, 2 ), b = round( b, 2 ), paired_pct = round( delta, 4 ) )
    row.update( {f"score_{i}": round( v, 2 ) for i, v in enumerate( scores, 1 )} )
    return row


# Apply the predeclared rule only to a full, balanced group of eight boots.
def report( rows ):
    if len( rows ) != 8 or len( {row["session"] for row in rows} ) != 8:
        raise ValueError( "Need eight independent boots" )
    values = [row["paired_pct"] for row in rows]
    return median( values ), median( map( abs, values ) ), sum( v > 0 for v in values )


# Keep the A/A control and each workload visible alongside the candidate.
def main( ):
    parser = argparse.ArgumentParser( )
    parser.add_argument( "root", type = Path )
    parser.add_argument( "output", type = Path )
    parser.add_argument( "--prefix", default = "J21" )
    modes = parser.add_mutually_exclusive_group( )
    modes.add_argument( "--controls-only", action = "store_true" )
    modes.add_argument( "--repeat-only", action = "store_true" )
    args = parser.parse_args( )
    rows = []
    identities = { }
    series = ["aa", "ab"]
    if args.controls_only:
        series = ["aa"]
    if args.repeat_only:
        series = ["ab"]
    for mode in series:
        for load, code in (("bytes", "B"), ("dhry", "D")):
            prefix = args.prefix + code + mode.upper( )
            group = [read_boot( args.root, prefix + str( i ), load, mode, i, identities ) for i in range( 1, 9 )]
            delta, noise, positives = report( group )
            print( load, mode, f"{delta:+.3f}% absolute {noise:.3f}% positive {positives}/8",
                   "A", median( row["a"] for row in group ), "B", median( row["b"] for row in group ) )
            print( [row["paired_pct"] for row in group] )
            rows.extend( group )
    with args.output.open( "w", newline = "" ) as f:
        writer = csv.DictWriter( f, fieldnames = list( rows[0] ), lineterminator = "\n" )
        writer.writeheader( )
        writer.writerows( rows )


if __name__ == "__main__":
    main( )
