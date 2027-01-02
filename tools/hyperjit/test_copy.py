"""Host-only checks of the A/A and A/B schedule, including sign reversal."""
import unittest

from copy_results import compare, report


# Validate the per-boot metric against known pairs.
class CopyTests( unittest.TestCase ):

    # Both orders must give the same sign. The first score only warms the code.
    def test_orders( self ):
        forward = [1, 100, 110, 110, 100, 100, 110]
        reverse = [999, 110, 100, 100, 110, 110, 100]
        reference = (100, 110, 2000 / 210)
        self.assertEqual( compare( forward, "00011001", "aa", 1 ), reference )
        self.assertEqual( compare( reverse, "00100110", "aa", 2 ), reference )
        self.assertEqual( compare( forward, "20022002", "ab", 1 ), reference )
        self.assertEqual( compare( reverse, "20200220", "ab", 2 ), reference )

    # Refuse mislabelled controls, missing values and non-finite numbers.
    def test_bad_inputs( self ):
        for schedule, scores in (("00011001", [10] * 7), ("20022002", [10] * 6),
                                 ("20022002", [10] * 6 + [float( "nan" )])):
            with self.assertRaises( ValueError ):
                compare( scores, schedule, "ab", 1 )

    # One bad boot does not dominate the median. Duplicated boots invalidate it.
    def test_repeats( self ):
        rows = [dict( session = i, paired_pct = 4 if i else -50 ) for i in range( 8 )]
        self.assertEqual( report( rows ), (4, 4, 7) )
        rows[0] = rows[1]
        with self.assertRaises( ValueError ):
            report( rows )


if __name__ == "__main__":
    unittest.main( )
