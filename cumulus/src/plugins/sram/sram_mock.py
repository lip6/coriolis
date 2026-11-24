
# This file is part of the Coriolis Software.
# Copyright (c) Sorbonne Université 2026-2026
#
# +-----------------------------------------------------------------+
# |                   C O R I O L I S                               |
# |      C u m u l u s  -  P y t h o n   T o o l s                  |
# |                                                                 |
# |  Author      :                    Jean-Paul CHAPUT              |
# |  E-mail      :            Jean-Paul.Chaput@lip6.fr              |
# | =============================================================== |
# |  Python      :       "./plugins/sram_mock.py"                   |
# +-----------------------------------------------------------------+

import sys
import re
import traceback
from   math                  import log2
from   ...CRL                import AllianceFramework, RoutingLayerGauge, Catalog, \
                                    Gds, Spice
from   ...helpers.io         import ErrorMessage, WarningMessage
from   ...helpers.overlay    import UpdateSession, CfgCache
from   ...helpers            import trace, l, u, n
from   ...Hurricane          import DataBase, Breakpoint, DbU, Box, Transformation, \
                                    Path, Layer, BasicLayer, Occurrence, Net, Cell, \
                                    NetExternalComponents, RoutingPad, Horizontal,  \
                                    Vertical, Contact, Pin, Plug, Instance, Pad,    \
                                    Library
from   ...                   import Cfg
from   ..block.configuration import GaugeConf


af = AllianceFramework.get()


class MockSRAM ( object ):

    def __init__ ( self
                 , sramName
                 , clockName
                 , resetName
                 , inputBusName
                 , outputBusName
                 , addressBusName
                 , writeEnableName
                 , outputEnableName
                 , beBusName
                 , words 
                 , width
                 , beWidth
                 , folds
                 , library=None
                 ):
        self.gauge            = GaugeConf()
        self.sramName         = sramName
        self.clockName        = clockName
        self.resetName        = resetName
        self.inputBusName     = inputBusName
        self.outputBusName    = outputBusName
        self.addressBusName   = addressBusName
        self.writeEnableName  = writeEnableName
        self.outputEnableName = outputEnableName
        self.beBusName        = beBusName
        self.words            = words
        self.width            = width
        self.beWidth          = beWidth
        self.folds            = folds
        self.cell             = None
        self.library          = None

    def createPin ( self, xGCell, yGCell, netDirection, pinDirection, name, index, trackOffset ):
        sliceHeight = self.gauge.sliceHeight

        netName = name
        if index is not None:
            netName = f'{netName}[{index}]'
        net = Net.create( self.cell, netName )
        net.setType( Net.Type.LOGICAL )
        net.setDirection( netDirection )
        net.setExternal( True )
        xCenter = xGCell*sliceHeight + sliceHeight//2
        yCenter = yGCell*sliceHeight + sliceHeight//2
        if pinDirection == RoutingLayerGauge.Horizontal:
            rlg     = self.gauge.hDeepRG
            axis    = self.gauge.getNearestHorizontalTrack( yCenter, GaugeConf.DeepDepth, 0 )
            axis   += trackOffset * self.gauge.hDeepRG.getPitch()
            segment = Horizontal.create( net
                                       , rlg.getLayer()
                                       , axis
                                       , rlg.getWireWidth()
                                       , xCenter - rlg.getPitch() * 2
                                       , xCenter + rlg.getPitch() * 2 )
        else:
            rlg     = self.gauge.vDeepRG
            axis    = self.gauge.getNearestVerticalTrack( xCenter, GaugeConf.DeepDepth, 0 )
            axis   += trackOffset * self.gauge.vDeepRG.getPitch()
            segment = Vertical.create( net
                                     , rlg.getLayer()
                                     , axis
                                     , rlg.getWireWidth()
                                     , yCenter - rlg.getPitch() * 2
                                     , yCenter + rlg.getPitch() * 2 )
        NetExternalComponents.setExternal( segment )

    def generate ( self ):
        """
        Generate the Cell of the SRAM. Words are verticals, so bit lines are
        horizontals. Address decoder is on top and sense amplifiers on the
        left. A guard of one GCell is added all around.
        """
        global af

        print( '  o  Building mock SRAM.' )
        print( '     - {}'.format( self.sramName ))
        print( '     - {} words of {} bits.'.format( self.words, self.width ))
        if not self.library:
            db           = DataBase.getDB()
            tech         = db.getTechnology()
            rootlib      = db.getRootLibrary()
            self.library = rootlib.getLibrary( 'MockSRAM' )
            if not self.library:
                self.library = Library.create( rootlib, 'MockSRAM' )
        
        addressWidth =     int( log2( self.words/self.folds ))
        foldsWidth   = 2 + int( log2( self.folds ))
        xSize        = 2 + (self.width *  self.folds)//2 + addressWidth
        ySize        = 2 +  self.words // self.folds     + foldsWidth

        sliceHeight = self.gauge.sliceHeight
        with UpdateSession():
            self.cell = Cell.create( self.library, self.sramName )
            self.cell.setAbutmentBox( Box( 0, 0, xSize*sliceHeight, ySize*sliceHeight ))
            self.cell.setFlags( Cell.Flags_TerminalNetlist|Cell.Flags_Placed|Cell.Flags_Routed )
            self.gauge.setRoutingBb( self.cell.getAbutmentBox() )

            rowDecoderWidth    = addressWidth * sliceHeight
            columnSelectHeight = foldsWidth   * sliceHeight

            rowDecoderCell  = Cell.create( self.library, self.sramName + '_row_decoder' )
            rowDecoderCell.setAbutmentBox( Box( 0
                                              , 0
                                              , rowDecoderWidth
                                              , (self.words//self.folds) * sliceHeight ))
            Instance.create( self.cell
                           , 'row_decoder'
                           , rowDecoderCell
                           , Transformation( sliceHeight
                                           , sliceHeight + columnSelectHeight
                                           , Transformation.Orientation.ID )
                           , Instance.PlacementStatus.FIXED )

            columnSelectCell = Cell.create( self.library, self.sramName + '_column_select' )
            columnSelectCell.setAbutmentBox( Box( 0
                                                , 0
                                                , ((self.width * self.folds)//2) * sliceHeight
                                                ,  columnSelectHeight ))
            Instance.create( self.cell
                           , 'column_select'
                           , columnSelectCell
                           , Transformation( sliceHeight + rowDecoderWidth
                                           , sliceHeight
                                           , Transformation.Orientation.ID )
                           , Instance.PlacementStatus.FIXED )

            generateBitMatrix = False
            if generateBitMatrix:
                bitCell = Cell.create( self.library, self.sramName + '_bit' )
                bitCell.setAbutmentBox( Box( 0, 0, sliceHeight//2, sliceHeight ))
                for xIndex in range(self.width):
                    for  yIndex in range(self.words):
                        Instance.create( self.cell
                                         , f'bit_{xIndex}x{yIndex}'
                                         , bitCell
                                         , Transformation( (xIndex * self.folds + yIndex% self.folds + 2) * (sliceHeight//2) + rowDecoderWidth
                                                         , (                      yIndex//self.folds + 1) *  sliceHeight     + columnSelectHeight
                                                         , Transformation.Orientation.ID )
                                         , Instance.PlacementStatus.FIXED )

            blockageBb = Box(           sliceHeight
                            ,           sliceHeight
                            , (xSize-1)*sliceHeight
                            , (ySize-1)*sliceHeight )
            blockageNet = Net.create( self.cell, 'blockageNet' )
            blockageNet.setType( Net.Type.BLOCKAGE )
            Pad.create( blockageNet, self.gauge.hDeepRG.getLayer().getBlockageLayer(), blockageBb )
            Pad.create( blockageNet, self.gauge.vDeepRG.getLayer().getBlockageLayer(), blockageBb )

            self.createPin( 1
                          , 0
                          , Net.Direction.IN
                          , RoutingLayerGauge.Vertical
                          , self.clockName
                          , None
                          , -4 )
            self.createPin( 1
                          , 0
                          , Net.Direction.IN
                          , RoutingLayerGauge.Vertical
                          , self.resetName
                          , None
                          , -2 )
            self.createPin( 1
                          , 0
                          , Net.Direction.IN
                          , RoutingLayerGauge.Vertical
                          , self.writeEnableName
                          , None
                          , 0 )
            self.createPin( 1
                          , 0
                          , Net.Direction.IN
                          , RoutingLayerGauge.Vertical
                          , self.outputEnableName
                          , None
                          , 2 )

            for i in range(self.width):
                self.createPin( (i * self.folds)//2 + 1 + addressWidth
                              , 0
                              , Net.Direction.IN
                              , RoutingLayerGauge.Vertical
                              , self.inputBusName
                              , i
                              , -4 + (i%2)*4 )
                self.createPin( (i * self.folds)//2 + 1 + addressWidth
                              , 0
                              , Net.Direction.OUT
                              , RoutingLayerGauge.Vertical
                              , self.outputBusName
                              , i
                              , -2 + (i%2)*4 )
            for i in range( int( log2( self.words ))):
                self.createPin( 0
                              , 3 + i*2
                              , Net.Direction.IN
                              , RoutingLayerGauge.Horizontal
                              , self.addressBusName
                              , i
                              , -2 )
            for i in range(self.beWidth):
                self.createPin( 0
                              , 3 + i*2
                              , Net.Direction.IN
                              , RoutingLayerGauge.Horizontal
                              , self.beBusName
                              , i
                              , 2 )

        return self.cell
            
