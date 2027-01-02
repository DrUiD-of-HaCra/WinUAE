"""Replay a proposed within-boot A/B schedule on identical A/A binaries."""
import csv
from pathlib import Path
from statistics import median


# Swap which label runs first on each successive boot and within adjacent pairs.
def paired( scores, index ):
    if len( scores ) != 7 or min( scores ) <= 0:
        raise ValueError( "Expected seven positive scores" )
    gaps = []
    for pair, (a, b) in enumerate( zip( scores[1::2], scores[2::2] ) ):
        if (pair+index) % 2:
            a, b = b, a
        gaps.append( 200 * (b-a) / (a+b) )
    return median( gaps )


# Keep each boot equally weighted and preserve the original order of each series.
def report( name, rows, prefix ):
    if len( rows ) != 8 or len( {row["session"] for row in rows} ) != 8:
        raise ValueError( "Expected eight distinct boots" )
    values = [paired( [float( row[prefix + str( i )] ) for i in range( 1, 8 )], index )
              for index, row in enumerate( rows )]
    print( name, f"{median( values ):+.2f}", f"{median( map( abs, values ) ):.2f}", f"{max( map( abs, values ) ):.2f}" )


# Read the published scores without starting an emulator.
def main( ):
    folder = Path( __file__ ).resolve( ).parents[2] / "docs" / "hyperjit"
    print( "series signed_median_pct median_absolute_pct largest_absolute_pct" )
    for file in ("controls.csv", "controls-repeat.csv"):
        with (folder / file).open( ) as f:
            rows = list( csv.DictReader( f ) )
        for core in ("2", "8"):
            group = [row for row in rows if row["core"] == core]
            report( group[0]["session"][:4], group, "dmips_" )
    with (folder / "window-timing.csv").open( ) as f:
        group = [row for row in csv.DictReader( f ) if row["mode"] == "baseline" and row["workload"] == "bytes"]
    report( "ByteLoops", group, "score_" )


if __name__ == "__main__":
    main( )
