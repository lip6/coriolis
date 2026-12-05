// -*- C++ -*-
//
// This file is part of the Coriolis Software.
// Copyright (c) UPMC 2008-2018, All Rights Reserved
//
// +-----------------------------------------------------------------+
// |                   C O R I O L I S                               |
// |      K i t e  -  D e t a i l e d   R o u t e r                  |
// |                                                                 |
// |  Author      :                    Jean-Paul CHAPUT              |
// |  E-mail      :       Jean-Paul.Chaput@asim.lip6.fr              |
// | =============================================================== |
// |  C++ Header  :   "./katana/Manipulator.h"                       |
// +-----------------------------------------------------------------+


#pragma  once
#include "hurricane/DbU.h"
#include "anabatic/Constants.h"
#include "katana/TrackSegment.h"


namespace Katana {

  using Hurricane::DbU;

  class TrackElement;
  class DataNegociate;
  class RoutingEvent;
  class SegmentFsm;


// -------------------------------------------------------------------
// Class Declaration  :  "::Manipulator".

  class Manipulator {
    public:
      static const uint32_t ToRipupLimit        = (1 <<  0);
      static const uint32_t PerpandToRipupLimit = (1 <<  1);
      static const uint32_t AllowExpand         = (1 <<  2);
      static const uint32_t NoExpand            = (1 <<  3);
      static const uint32_t PerpandicularsFirst = (1 <<  4);
      static const uint32_t ToMoveUp            = (1 <<  5);
      static const uint32_t AllowLocalMoveUp    = (1 <<  6);
      static const uint32_t AllowTerminalMoveUp = (1 <<  7);
      static const uint32_t AllowShortPivotUp   = (1 <<  8);
      static const uint32_t NoDoglegReuse       = (1 <<  9);
      static const uint32_t LeftAxisHint        = (1 << 10);
      static const uint32_t RightAxisHint       = (1 << 11); 
      static const uint32_t NotOnLastRipup      = (1 << 12); 
      static const uint32_t IgnoreContacts      = (1 << 13); 
      static const uint32_t IgnoreLowUpDensity  = (1 << 14); 
      static const uint32_t Uncaged             = 0;
      static const uint32_t LeftCaged           = (1 << 15); 
      static const uint32_t RightCaged          = (1 << 16); 
      static const uint32_t FullyCaged          = LeftCaged|RightCaged;
    public:
                                  Manipulator             ( TrackElement*, SegmentFsm& );
                                 ~Manipulator             ();
             uint32_t             getLongWireUpThreshold1 () const;
             double               getLongWireUpReserve1   () const;
      inline TrackElement*        getSegment              () const;
      inline DataNegociate*       getData                 () const;
      inline RoutingEvent*        getEvent                () const;
      inline const Layer*         getLayer                () const;
      inline DbU::Unit            getPitch                () const;
      inline DbU::Unit            getPPitch               () const;
             bool                 canRipup                ( uint32_t flags=0 ) const;
             uint32_t             isCaged                 ( DbU::Unit ) const;
             bool                 ripup                   ( uint32_t type, DbU::Unit axisHint=0 );
             bool                 ripupPerpandiculars     ( uint32_t flags=0 );
             void                 repackPerpandiculars    ( uint32_t flags );
             void                 reprocessPerpandiculars ();
             void                 reprocessParallels      ();
             void                 avoidStackedVias        ( DbU::Unit axis );
             bool                 avoidBlockage           ();
             bool                 ripple                  ();
             bool                 minimize                ();
             bool                 dragMinimize            ();
             bool                 slacken                 ( Flags flags=Flags::NoFlags );
             bool                 pivotUp                 ();
             bool                 pivotDown               ();
             bool                 moveUp                  ( uint32_t flags=0 );
             bool                 makeDogleg              ();
             bool                 makeDogleg              ( DbU::Unit );
             bool                 makeDogleg              ( Interval, Flags=Flags::NoFlags );
             bool                 relax                   ( Interval, uint32_t flags=AllowExpand );
             bool                 relaxVH                 ( uint32_t flags=AllowExpand );
             bool                 insertInTrack           ( size_t icost );
             bool                 shrinkToTrack           ( size_t    icost
                                                          , uint32_t  flags=0
                                                          , DbU::Unit leftAxisHint=0
                                                          , DbU::Unit rightAxisHint=0
                                                          );
             bool                 forceToTrack            ( size_t icost );
             bool                 forceOverLocals         ();
    private:
             bool                 _insertInTrack          ( size_t icost, size_t itrack );
             bool                 _shrinkToTrack          ( size_t     icost
                                                          , size_t     itrack
                                                          , uint32_t   flags
                                                          , DbU::Unit  leftAxisHint
                                                          , DbU::Unit  rightAxisHint
                                                          );
             bool                 _forceToTrack           ( size_t icost, size_t itrack );
    private:
      TrackElement*   _segment;
      DataNegociate*  _data;
      RoutingEvent*   _event;
      SegmentFsm&     _fsm;
      GCellsSegments& _gcells;
  };


  inline TrackElement*  Manipulator::getSegment () const { return _segment; }
  inline DataNegociate* Manipulator::getData    () const { return _data; }
  inline RoutingEvent*  Manipulator::getEvent   () const { return _event; }
  inline const Layer*   Manipulator::getLayer   () const { return _segment->getLayer(); }
  inline DbU::Unit      Manipulator::getPitch   () const { return _segment->getPitch(); }
  inline DbU::Unit      Manipulator::getPPitch  () const { return _segment->getPPitch(); }


}  // Katana namespace.
