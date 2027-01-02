"""Verify eight A/A sessions and write the per-boot measurements as CSV."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import statistics
import sys

from controls import verify


# A symmetric gap gives the same answer when labels A and B exchange roles.
def gap( a, b ):
    return 200 * abs( a - b ) / (a + b)


# Return the median of available host readings without turning missing data into zero.
def reading( samples, key ):
    values = [row[key] for row in samples if row[key] is not None]
    return round( statistics.median( values ), 3 ) if values else "NA"


# Recheck guest output, configuration, executable identity and timing summaries.
def sessions( root, prefix ):
    reference = None
    records = []
    for index, label in enumerate( "ABBABAAB", 1 ):
        name = f"{prefix}{index}{label}"
        out = root / name
        control = json.loads( (out / "control.json").read_text( ) )
        identity, result = verify( root, name )
        if control["identity"] != identity or control["core"] != result["core"]:
            raise ValueError( f"Stale controls in {name}" )
        current = (identity, control["core"], control["sibling"])
        if reference and reference != current:
            raise ValueError( f"Different control in {name}" )
        reference = current
        cfg = hashlib.sha256( (out / "run.uae").read_bytes( ) ).hexdigest( )
        if cfg != result["sha256"]["run.uae"]:
            raise ValueError( f"Configuration changed in {name}" )
        with (out / "scores.csv").open( ) as f:
            rows = list( csv.DictReader( f ) )
        if [int( row["run"] ) for row in rows] != list( range( 1, 8 ) ):
            raise ValueError( f"Missing samples in {name}" )
        scores = []
        for row in rows:
            score = float( row["dmips"] )
            seconds = float( row["seconds"] )
            if int( row["iterations"] ) != 8000000 or seconds <= 0 or not math.isclose(
                    score, 8000000 / seconds / 1757, abs_tol = 0.1 ):
                raise ValueError( f"Invalid Dhrystone result in {name}" )
            scores.append( score )
        guest = sum( float( row["seconds"] ) for row in rows )
        host = result["host_seconds"]
        if not math.isclose( guest, result["timed_seconds"] ) or statistics.median( scores ) != result["median"]:
            raise ValueError( f"Stale timing report in {name}" )
        samples = control["samples"]
        record = dict( session = name, core = control["core"], sibling = control["sibling"],
                       startup_warm_s = round( result["startup_and_warm"], 6 ),
                       host_s = round( host, 6 ), guest_s = round( guest, 6 ),
                       clock_error_pct = round( 100 * (guest - host) / host, 4 ),
                       median_dmips = result["median"], samples = len( samples ) )
        for field in ("mhz", "performance_pct", "busy_pct", "sibling_pct"):
            record[field] = reading( samples, field )
        for phase in ("before", "after"):
            for key, value in control[phase].items( ):
                record[f"{key}_{phase}"] = value if value is not None else "NA"
        record["config_sha256"] = cfg
        record.update( {f"dmips_{i}": score for i, score in enumerate( scores, 1 )} )
        records.append( record )
    return records


# Print spreadsheet-ready data to stdout and comparison diagnostics to stderr.
def summarize( root, prefix ):
    records = sessions( root, prefix )
    writer = csv.DictWriter( sys.stdout, fieldnames = list( records[0] ), lineterminator = "\n" )
    writer.writeheader( )
    writer.writerows( records )
    within = [gap( row[f"dmips_{i}"], row[f"dmips_{i+1}"] )
              for row in records for i in (1, 3, 5)]
    print( "Within-boot gap (%)", len( within ), "pairs, median",
           round( statistics.median( within ), 2 ), "max", round( max( within ), 2 ), file = sys.stderr )
    for field in ("median_dmips", "host_s"):
        values = [row[field] for row in records]
        gaps = [gap( a, b ) for a, b in zip( values[::2], values[1::2] )]
        print( field, "median", statistics.median( values ), "range", min( values ), max( values ),
               "pair gaps (%)", [round( g, 2 ) for g in gaps],
               "median gap (%)", round( statistics.median( gaps ), 2 ), file = sys.stderr )


if __name__ == "__main__":
    parser = argparse.ArgumentParser( )
    parser.add_argument( "root", type = Path )
    parser.add_argument( "prefix" )
    args = parser.parse_args( )
    summarize( args.root, args.prefix )
