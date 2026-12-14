#!/usr/bin/python

"""
Unit tests of the post-placement clock tree helpers (plugins.block.nldm and
plugins.block.cts). They need no technology nor placed design, run them with:

    python3 -m unittest test_cts.py
"""

import os
import tempfile
import unittest
from   coriolis.Hurricane          import DbU, Box, Point
from   coriolis.plugins.block.nldm import NldmLibrary
from   coriolis.plugins.block      import cts


Liberty = """
library (test) {
  time_unit : "1ps";
  capacitive_load_unit (1,ff);
  lu_table_template (load_only) {
    variable_1 : total_output_net_capacitance;
    index_1 ("0.0, 100.0, 200.0");
  }
  lu_table_template (slew_only) {
    variable_1 : input_net_transition;
    index_1 ("0.0, 500.0");
  }
  lu_table_template (slew_load) {
    variable_1 : input_net_transition;
    variable_2 : total_output_net_capacitance;
    index_1 ("0.0, 1000.0");
    index_2 ("0.0, 100.0, 200.0");
  }
  lu_table_template (load_slew) {
    variable_1 : total_output_net_capacitance;
    variable_2 : input_net_transition;
    index_1 ("0.0, 100.0, 200.0");
    index_2 ("0.0, 1000.0");
  }
  cell (buf) {
    pin (A) { direction : input; capacitance : 10.0; }
    pin (Z) {
      direction : output;
      max_capacitance : 300.0;
      timing () {
        related_pin : "A";
        cell_rise (load_only) { values ("1000.0, 2000.0, 3000.0"); }
        cell_fall (slew_only) { values ("1000.0, 2000.0"); }
        rise_transition (slew_load) {
          values ("1000.0, 2000.0, 3000.0", \\
                  "11000.0, 12000.0, 13000.0");
        }
        fall_transition (load_slew) {
          values ("1000.0, 11000.0", "2000.0, 12000.0", "3000.0, 13000.0");
        }
      }
    }
  }
  cell (bad) {
    pin (Z) {
      timing () {
        related_pin : "A";
        cell_rise (load_only) { values ("1.0, 2.0"); }
      }
    }
  }
}
"""


class NldmTest ( unittest.TestCase ):

    @classmethod
    def setUpClass ( cls ):
        fd, cls.path = tempfile.mkstemp( suffix='.lib' )
        with os.fdopen( fd, 'w' ) as stream:
            stream.write( Liberty )
        cls.library = NldmLibrary( cls.path )

    @classmethod
    def tearDownClass ( cls ):
        os.remove( cls.path )

    def testUnits ( self ):
        cell = self.library.getCell( 'buf' )
        self.assertAlmostEqual( cell.pins['A'], 0.01 )
        self.assertAlmostEqual( cell.maxCap['Z'], 0.3 )

    def testLoadOnly ( self ):
        cell = self.library.getCell( 'buf' )
        self.assertAlmostEqual( cell.lookup('cell_rise', 0.3, 0.15), 2.5 )
        self.assertAlmostEqual( cell.lookup('cell_rise', 0.0, 0.0 ), 1.0 )

    def testSlewOnly ( self ):
        cell = self.library.getCell( 'buf' )
        self.assertAlmostEqual( cell.lookup('cell_fall', 0.25, 0.1), 1.5 )

    def testTwoDimensions ( self ):
        cell = self.library.getCell( 'buf' )
        self.assertAlmostEqual( cell.lookup('rise_transition', 0.5, 0.15), 7.5 )
        self.assertAlmostEqual( cell.lookup('rise_transition', 1.0, 0.2 ), 13.0 )

    def testLoadFirstTemplate ( self ):
        """A load x slew table must give the same values as its transpose."""
        cell = self.library.getCell( 'buf' )
        for slew, load in ( (0.5, 0.15), (1.0, 0.2), (0.0, 0.0), (0.25, 0.05) ):
            self.assertAlmostEqual( cell.lookup('fall_transition', slew, load)
                                  , cell.lookup('rise_transition', slew, load) )

    def testExtrapolation ( self ):
        cell = self.library.getCell( 'buf' )
        self.assertAlmostEqual( cell.lookup('cell_rise', 0.0, 0.3), 4.0 )

    def testMissingCell ( self ):
        self.assertIsNone( self.library.getCell( 'nothere' ))

    def testBadValuesCount ( self ):
        with self.assertRaises( ValueError ):
            self.library.getCell( 'bad' )

    def loadVariant ( self, unitLine ):
        """Load the test library with another capacitive_load_unit line."""
        fd, path = tempfile.mkstemp( suffix='.lib' )
        with os.fdopen( fd, 'w' ) as stream:
            stream.write( Liberty.replace( 'capacitive_load_unit (1,ff);', unitLine ))
        try:
            return NldmLibrary( path )
        finally:
            os.remove( path )

    def testQuotedUnits ( self ):
        """The unit may be quoted, and the line continued (as in the gf180mcu IO libraries)."""
        for unitLine in ( 'capacitive_load_unit (1,"ff");', 'capacitive_load_unit(1.000000, \\\n  "ff");' ):
            library = self.loadVariant( unitLine )
            self.assertAlmostEqual( library.capScale, 1e-3 )
            self.assertAlmostEqual( library.getCell( 'buf' ).pins['A'], 0.01 )

    def testUnknownUnit ( self ):
        """A unit that cannot be read must not be silently taken as pF."""
        for unitLine in ( 'capacitive_load_unit (1,af);', 'capacitive_load_unit (one,ff);' ):
            with self.assertRaises( ValueError ):
                self.loadVariant( unitLine )


class FakeInstance ( object ):

    def __init__ ( self, x, y ):
        self.box = Box( DbU.fromLambda(x), DbU.fromLambda(y), DbU.fromLambda(x+2), DbU.fromLambda(y+2) )

    def getAbutmentBox ( self ):
        return self.box


class FakePlug ( object ):

    count = 0

    def __init__ ( self, x, y ):
        FakePlug.count += 1
        self.id       = FakePlug.count
        self.instance = FakeInstance( x, y )

    def getId       ( self ): return self.id
    def getInstance ( self ): return self.instance


class PartitionTest ( unittest.TestCase ):

    def check ( self, plugs, maxSinks ):
        groups = cts.partitionSinks( plugs, maxSinks )
        self.assertEqual( len(groups), (len(plugs) + maxSinks - 1) // maxSinks )
        self.assertTrue( all( 0 < len(group) <= maxSinks for group in groups ))
        ids = sorted( plug.getId() for group in groups for plug in group )
        self.assertEqual( ids, sorted( plug.getId() for plug in plugs ))
        return groups

    def testFewSinks ( self ):
        plugs = [ FakePlug(10*i, 0) for i in range(5) ]
        self.assertEqual( cts.partitionSinks( plugs, 8 ), [ plugs ] )

    def testSizes ( self ):
        for count, maxSinks in ( (37, 8), (16, 4), (17, 4), (100, 16), (3, 2) ):
            plugs = [ FakePlug( (7*i) % 50, (13*i) % 40 ) for i in range(count) ]
            self.check( plugs, maxSinks )

    def testClusters ( self ):
        """Two far apart clusters of 8 sinks give two groups, one per cluster."""
        left   = [ FakePlug(        i % 3, i // 3 ) for i in range(8) ]
        right  = [ FakePlug( 1000 + i % 3, i // 3 ) for i in range(8) ]
        groups = self.check( left + right, 8 )
        for group in groups:
            xs = [ plug.getInstance().getAbutmentBox().getCenter().getX() for plug in group ]
            self.assertTrue( max(xs) - min(xs) < DbU.fromLambda(100) )


def spanLoad ( plugs ):
    """A load growing with the number of plugs and with their spread."""
    xs = [ DbU.toLambda( plug.getInstance().getAbutmentBox().getCenter().getX() ) for plug in plugs ]
    ys = [ DbU.toLambda( plug.getInstance().getAbutmentBox().getCenter().getY() ) for plug in plugs ]
    return len(plugs) + (max(xs) - min(xs)) + (max(ys) - min(ys))


class PartitionByLoadTest ( unittest.TestCase ):

    def check ( self, plugs, maxSinks, slack ):
        groups    = cts.partitionSinksByLoad( plugs, maxSinks, spanLoad, slack )
        minGroups = (len(plugs) + maxSinks - 1) // maxSinks
        self.assertEqual( len(groups), max( minGroups, min( len(plugs) - 1, -(-minGroups*(10+int(10*slack))//10) )))
        self.assertTrue( all( 0 < len(group) <= maxSinks for group in groups ))
        ids = sorted( plug.getId() for group in groups for plug in group )
        self.assertEqual( ids, sorted( plug.getId() for plug in plugs ))
        return groups

    def testFewSinks ( self ):
        plugs = [ FakePlug(10*i, 0) for i in range(4) ]
        self.assertEqual( cts.partitionSinksByLoad( plugs, 4, spanLoad ), [ plugs ] )

    def testSizes ( self ):
        for count, maxSinks in ( (37, 4), (16, 4), (17, 3), (100, 4), (3, 2) ):
            plugs = [ FakePlug( (7*i) % 50, (13*i) % 40 ) for i in range(count) ]
            self.check( plugs, maxSinks, 0.0 )
            self.check( plugs, maxSinks, 0.2 )

    def testConverges ( self ):
        """Always fewer groups than plugs, so that each level of a tree merges some of them."""
        for count in range( 3, 13 ):
            for maxSinks in ( 2, 3, 4 ):
                if count <= maxSinks: continue
                plugs = [ FakePlug( 100*i, 0 ) for i in range(count) ]
                for slack in ( 0.2, 1.0 ):
                    self.assertLess( len( self.check( plugs, maxSinks, slack )), count )

    def testBalance ( self ):
        """A dense cluster and a few spread sinks: the heaviest group gets lighter than by numbers."""
        dense  = [ FakePlug( i % 4, i // 4 ) for i in range(16) ]
        sparse = [ FakePlug( 1000*(i+1), 0 ) for i in range(4) ]
        plugs  = dense + sparse
        byCount = cts.partitionSinks( plugs, 4 )
        byLoad  = self.check( plugs, 4, 0.2 )
        self.assertLess( max( spanLoad(group) for group in byLoad )
                       , max( spanLoad(group) for group in byCount ))


class TreeLengthTest ( unittest.TestCase ):

    def testLengths ( self ):
        p = lambda x, y: Point( DbU.fromLambda(x), DbU.fromLambda(y) )
        self.assertEqual( cts.getTreeLength( [ p(0,0) ] ), 0 )
        self.assertEqual( cts.getTreeLength( [ p(0,0), p(3,4) ] ), DbU.fromLambda(7) )
        # A line: the tree goes through the points in order.
        self.assertEqual( cts.getTreeLength( [ p(0,0), p(20,0), p(10,0) ] ), DbU.fromLambda(20) )
        # A cross around the center: four arms of length 10.
        self.assertEqual( cts.getTreeLength( [ p(0,0), p(10,0), p(-10,0), p(0,10), p(0,-10) ] )
                        , DbU.fromLambda(40) )


if __name__ == '__main__':
    unittest.main()
