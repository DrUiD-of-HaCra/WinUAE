"""Host-only checks for the HyperJIT benchmark parser and control identities."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import MagicMock, Mock

from controls import verify
from run import byte_results, wait_for
from summarize import gap


# Test failure paths without launching an emulator or touching a real DH0.
class ControlTests( unittest.TestCase ):

    # Make the completion marker appear between two polls.
    def test_completion_race( self ):
        marker = MagicMock( )
        (marker.parent / "finished").exists.return_value = True
        marker.exists.side_effect = [False, True]
        process = Mock( )
        process.poll.return_value = None
        self.assertGreater( wait_for( marker, process ), 0 )

    # Reject a finished guest that never produced the requested marker.
    def test_missing_result( self ):
        marker = MagicMock( )
        (marker.parent / "finished").exists.return_value = True
        marker.exists.return_value = False
        process = Mock( )
        process.poll.return_value = None
        with self.assertRaises( RuntimeError ):
            wait_for( marker, process )

    # Check that reversing control labels cannot affect the reported gap.
    def test_pair_gap( self ):
        self.assertEqual( gap( 100, 100 ), 0 )
        self.assertEqual( gap( 90, 110 ), 20 )
        self.assertEqual( gap( 110, 90 ), 20 )

    # Reject partial results even when the small correctness test has passed.
    def test_byte_samples( self ):
        with tempfile.TemporaryDirectory( ) as folder:
            out = Path( folder )
            path = out / "scores.csv"
            rows = ["PASS 640 9ef5c9a1"] + [f"RUN {n} 400000 709379 709379" for n in range( 1, 8 )]
            path.write_text( "\n".join( rows ) )
            self.assertEqual( byte_results( out, False )["median"], 400000 )
            for invalid in (rows[:-1], ["FAIL"] + rows[1:], rows + rows[-1:]):
                path.write_text( "\n".join( invalid ) )
                with self.assertRaises( RuntimeError ):
                    byte_results( out, False )

    # Ignore the session nonce while detecting changed settings and binaries.
    def test_identity( self ):
        with tempfile.TemporaryDirectory( ) as folder:
            root = Path( folder )
            out = root / "A"
            work = root / "dh0/A"
            out.mkdir( )
            work.mkdir( parents = True )
            hashes = { }
            for path in (out / "winuae64.exe", work / "Dhry"):
                path.write_bytes( b"test" )
                hashes[path.name] = hashlib.sha256( b"test" ).hexdigest( )
            (out / "result.json").write_text( json.dumps( dict( mode = "baseline", sha256 = hashes ) ) )
            cfg = out / "run.uae"
            cfg.write_text( "config_description=A\ncachesize=16384\n" )
            original = verify( root, "A" )[0]
            cfg.write_text( "config_description=B\ncachesize=16384\n" )
            self.assertEqual( original, verify( root, "A" )[0] )
            cfg.write_text( "config_description=B\ncachesize=0\n" )
            self.assertNotEqual( original, verify( root, "A" )[0] )
            (work / "Dhry").write_bytes( b"changed" )
            with self.assertRaises( RuntimeError ):
                verify( root, "A" )


if __name__ == "__main__":
    unittest.main( )
