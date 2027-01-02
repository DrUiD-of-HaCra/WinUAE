"""Host-only checks for marker-scoped attribution and stale input rejection."""
from pathlib import Path
import tempfile
import unittest

from window import sample, site, verify


# Exercise boundaries using synthetic addresses and a minimal symbol table.
class WindowTests( unittest.TestCase ):

    # Both guest branch targets must follow the relocated loop.
    def test_relocated_copy( self ):
        for pc in (0x1234, 0x40150000):
            b = dict( pc = pc, guest_hex = "121910c166fa", target1 = pc, target2 = pc + 6 )
            self.assertEqual( site( b ), "copy" )
            b["target1"] += 2
            self.assertEqual( site( b ), "other_body" )

    # Reject code cache reuse instead of assigning sampled PCs to future translations.
    def test_ranges( self ):
        table = ([ (10, "op_4c40", "cpuemu_40.obj", 0) ], [10], 20, 2)
        meta = dict( module = 0x100, cache = 1000, capacity = 100, gate = 2000, gate_size = 5, entries = 9 )
        blocks = []
        for i, (prefix, d1, d2) in enumerate( [("121910c166fa", 0, 6), ("121910186704", 6, 10), ("b20067f6", -6, 4)] ):
            blocks.append( dict( id = i, address = 1000 + 10 * i, pc = 100, target1 = 100 + d1,
                                target2 = 100 + d2, guest_hex = prefix, size = 5, span = 8 ) )
        with tempfile.TemporaryDirectory( ) as tmp:
            path = Path( tmp )
            (path / "winuaelog.txt").write_text( "&build_comp = 102\n" )
            (path / "hot.csv.samples").write_text(
                "rip,used\n1000,1\n1005,1\n1008,1\n1010,1\n1014,2\n1020,3\n2000,3\n266,3\n276,3\n" )
            counts = sample( path, meta, blocks, table )
            self.assertEqual( counts["cache_other"], 2 )
            for key in ("copy", "compare_load", "compare_branch", "stub", "gate", "interpreter", "external"):
                self.assertEqual( counts[key], 1 )
            blocks[2]["address"] = 1001
            with self.assertRaisesRegex( ValueError, "Cache reuse" ):
                sample( path, meta, blocks, table )
            meta["module"] += 10
            with self.assertRaisesRegex( ValueError, "Linker map" ):
                sample( path, meta, blocks, table )

    # Changing a configuration after the run invalidates the batch.
    def test_changed_configuration( self ):
        with tempfile.TemporaryDirectory( ) as tmp:
            path = Path( tmp )
            (path / "run.uae").write_text( "cpu_model=68040\n" )
            with self.assertRaisesRegex( ValueError, "Changed file" ):
                verify( path, dict( workload = "dhry", sha256 = {"run.uae": "stale"} ), { } )


if __name__ == "__main__":
    unittest.main( )
