// -*- C++ -*-
//
// This file is part of the Coriolis Software.
// Copyright (c) Sorbonne Université 2008-2022, All Rights Reserved
//
// +-----------------------------------------------------------------+
// |                   C O R I O L I S                               |
// |    K a t a n a  -  D e t a i l e d   R o u t e r                |
// |                                                                 |
// |  Author      :                    Jean-Paul CHAPUT              |
// |  E-mail      :            Jean-Paul.Chaput@lip6.fr              |
// | =============================================================== |
// |  C++ Module  :       "./Manipulator.cpp"                        |
// +-----------------------------------------------------------------+


#include "hurricane/DebugSession.h"
#include "hurricane/Bug.h"
#include "katana/Track.h"
#include "katana/Tracks.h"
#include "katana/DataNegociate.h"
#include "katana/RoutingPlane.h"
#include "katana/RoutingEvent.h"
#include "katana/SegmentFsm.h"
#include "katana/Manipulator.h"
#include "katana/KatanaEngine.h"


namespace {

  using namespace std;
  using namespace Hurricane;
  using namespace Katana;
  using Anabatic::GCell;


// -------------------------------------------------------------------
// Class  :  "LvGCandidate".

  class LvGCandidate {
    public:
      struct Compare {
          inline bool  operator() ( const LvGCandidate& lhs, const LvGCandidate& rhs ) const;
      };
    public:
      inline                  LvGCandidate ( TrackElement* segment=NULL, Interval overlap=Interval(), size_t terminals=0 );
      inline  TrackElement*   getSegment   () const;
      inline  const Interval& getOverlap   () const;
      inline  size_t          getTerminals () const;
    private:
      TrackElement* _segment;
      Interval      _overlap;
      size_t        _terminals;
  };

  inline  LvGCandidate::LvGCandidate ( TrackElement* segment, Interval overlap, size_t terminals )
    : _segment  (segment)
    , _overlap  (overlap)
    , _terminals(terminals)
  { }

  inline  TrackElement*   LvGCandidate::getSegment   () const { return _segment; }
  inline  const Interval& LvGCandidate::getOverlap   () const { return _overlap; }
  inline  size_t          LvGCandidate::getTerminals () const { return _terminals; }

  inline bool  LvGCandidate::Compare::operator() ( const LvGCandidate& lhs, const LvGCandidate& rhs ) const
  {
    if ( lhs.getTerminals() != rhs.getTerminals() )
      return lhs.getTerminals() < rhs.getTerminals();

    if ( lhs.getOverlap() != rhs.getOverlap() )
      return lhs.getOverlap().getSize() > rhs.getOverlap().getSize();

    return lhs.getSegment()->getAxis() < rhs.getSegment()->getAxis();
  }


}  // Anonymous namespace.


namespace Katana {

  using Hurricane::Bug;

// -------------------------------------------------------------------
// Class  :  "Manipulator".

  Manipulator::Manipulator ( TrackElement* segment, SegmentFsm& S )
    : _segment(segment)
    , _data   (NULL)
    , _event  (NULL)
    , _fsm    (S)
    , _gcells (GCellsSegments::create( dynamic_cast<TrackSegment*>(segment), 0 ))
  {
    if (not _segment)
      throw Error( "Manipulator::Manipulator(): cannot build upon a NULL TrackElement." );

    DebugSession::open( _segment->getNet(), 156, 160 );

    _data = _segment->getDataNegociate();
    if (_data) _event = _data->getRoutingEvent();
  }


  Manipulator::~Manipulator ()
  { DebugSession::close(); }


  uint32_t  Manipulator::getLongWireUpThreshold1 () const { return Session::getConfiguration()->getLongWireUpThreshold1(); }
  double    Manipulator::getLongWireUpReserve1   () const { return Session::getConfiguration()->getLongWireUpReserve1(); }


  bool  Manipulator::canRipup ( uint32_t flags ) const
  {
    if (_data) {
      if (not _event or _event->isUnimplemented()) return false;

      uint32_t limit = Session::getKatanaEngine()->getRipupLimit(_segment);
      uint32_t count = _data->getRipupCount() + ((flags & NotOnLastRipup) ? 1 : 0);

      return (count < limit);
    }
    return false;
  }


  uint32_t  Manipulator::isCaged ( DbU::Unit axis ) const
  {
    Track* track = _segment->getTrack();
    if (not track) return Uncaged;

    uint32_t      cagedState = Uncaged;
    TrackElement* neighbor   = _segment->getPrevious();
    if (neighbor and (neighbor->isFixed() or neighbor->isBlockage() or neighbor->isFixedSpanRp())) {
      if (abs(axis - neighbor->getTargetU()) < getPPitch()*2) {
        cdebug_log(159,0) << "Left caged by " << neighbor << endl;
        cagedState |= LeftCaged;
      }
    }

    neighbor = _segment->getNext();
    if (neighbor and (neighbor->isFixed() or neighbor->isBlockage() or neighbor->isFixedSpanRp())) {
      if (abs(axis - neighbor->getSourceU()) < getPPitch()*2) {
        cdebug_log(159,0) << "Right caged by " << neighbor << endl;
        cagedState |= RightCaged;
      }
    }

    return cagedState;
  }


  bool  Manipulator::ripup ( uint32_t type, DbU::Unit axisHint )
  {
    cdebug_log(159,1) << "Manipulator::ripup()" << endl;

    if (not canRipup())      { cdebug_tabw(159,-1); return false; }
    if (_segment->isFixed()) { cdebug_tabw(159,-1); return false; }
    if (_data == NULL)       { cdebug_tabw(159,-1); return true;  }

    _fsm.addAction( _segment, type, axisHint );
    if (_segment->isDrag()) {
      set<TrackElement*>  canonicals;
      for ( TrackElement* perpand
              : _segment->getPerpandiculars().getSubSet(TrackElements_UniqCanonical(canonicals)) ) {
        if (not _fsm.hasAction(perpand))
          Manipulator(perpand,_fsm).ripup( SegmentAction::OtherRipup|SegmentAction::EventLevel1 );
      }
    }
    cdebug_tabw(159,-1);
    return true;
  }


  bool  Manipulator::ripupPerpandiculars ( uint32_t flags )
  {
    cdebug_log(159,1) << "Manipulator::ripupPerpandiculars() - " << flags << endl;

    bool       success                  = true;
    bool       cagedPerpandiculars      = false;
    Interval   constraints              ( _event->getConstraints() );
    Interval   perpandicularConstraints ( constraints );
    size_t     placedPerpandiculars     = 0;
    uint32_t   parallelActionFlags      = SegmentAction::SelfRipup|SegmentAction::EventLevel4;
    uint32_t   perpandicularActionFlags = SegmentAction::SelfRipupPerpand;
    DbU::Unit  pPitch                   = _segment->getPitch();
    DbU::Unit  promoteLength            = 10 * pPitch;
    bool       ignoreGLength            =
         ((getData()->getState() >= DataNegociate::Minimize           ) and (getData()->getStateCount() >= 2))
      or ((getData()->getState() == DataNegociate::RipupPerpandiculars) and (getData()->getStateCount() >= 2))
      or  (getData()->getState() >= DataNegociate::Slacken            );

    if (flags & Manipulator::PerpandicularsFirst) {
      cdebug_log(159,0) << "Ripup perpandicular first flag." << endl;
      parallelActionFlags      &= ~SegmentAction::EventLevel4;
      perpandicularActionFlags |=  SegmentAction::EventLevel4;
      if (flags & Manipulator::ToRipupLimit)
        perpandicularActionFlags |=  SegmentAction::ToRipupLimit;
    } else {
      if (flags & Manipulator::ToRipupLimit)
        parallelActionFlags |=  SegmentAction::ToRipupLimit;
    }

    cdebug_log(159,0) << "Pure constraints: " << constraints << endl;

    Track* track = NULL;
    const vector<TrackElement*>& perpandiculars = _event->getPerpandiculars();

    bool nonPrefFounds = false;
    for ( size_t i=0 ; i < perpandiculars.size() ; i++ ) {
      cdebug_log(159,0) << "| " << perpandiculars[i] << endl;

      track = perpandiculars[i]->getTrack();
      DataNegociate* dataPp = perpandiculars[i]->getDataNegociate();

      if (not track) {
      // The perpandicular is not placed yet.
        if (perpandiculars[i]->canPromoteToPref(Flags::IgnoreRipupState)) {
          cdebug_log(159,0) << "Promote non-pref perpandicular" << endl;
          Flags         flags    = Flags::NoFlags;
          AutoContact*  terminal = nullptr;
          TrackElement* parallel = Session::lookup( perpandiculars[i]->base()->getNonPrefPerpand( terminal, flags ));
          cdebug_log(159,0) << "parallel " << parallel << endl;
          if (parallel and (ignoreGLength or (parallel->getLength() < promoteLength)) and (parallel->getBreakLevel() < 2)) {
            parallel->makeDogleg( terminal->getGCell(), nullptr, flags );
            nonPrefFounds = true;
          }
        } else if (perpandiculars[i]->isFixedAxis()) {
          RoutingPlane* plane = Session::getKatanaEngine()->getRoutingPlaneByLayer(perpandiculars[i]->getLayer());
          Track*        track = plane->getTrackByPosition( perpandiculars[i]->getAxis() );
          if (track) {
            TrackElement* other = track->getSegment( _segment->getAxis() );
            if (other and (other->getNet() != _segment->getNet()) ) {
              _fsm.addAction( other, SegmentAction::OtherRipup );
            }
          }
        } else {
          if (flags & Manipulator::PerpandicularsFirst) {
            _fsm.addAction( perpandiculars[i], perpandicularActionFlags );
          }
        }
        continue;
      }

      if (perpandiculars[i]->canPromoteToPref(Flags::IgnoreRipupState)) {
        cdebug_log(159,0) << "One perpandicular is non-pref, promote to pref." << endl;
        cdebug_tabw(159,-1);
        Flags         flags    = Flags::NoFlags;
        AutoContact*  terminal = nullptr;
        TrackElement* parallel = Session::lookup( perpandiculars[i]->base()->getNonPrefPerpand( terminal, flags ));
        if (parallel and (ignoreGLength or (parallel->getLength() < promoteLength)) and (parallel->getBreakLevel() < 2)) {
          parallel->makeDogleg( terminal->getGCell(), nullptr, Flags::NoFlags );
          nonPrefFounds = true;
          continue;
        }
      }

      uint32_t dislodgeCaged = Manipulator(perpandiculars[i],_fsm).isCaged( _event->getSegment()->getAxis() );
      if (dislodgeCaged) cagedPerpandiculars = true;

      placedPerpandiculars++;

    // Try to ripup the perpandicular.
      if ( (flags & Manipulator::ToMoveUp) and (dataPp->getState() < DataNegociate::MoveUp) ) {
        cdebug_log(159,0) << "Force move up of perpandicular." << endl;
        dataPp->setState( DataNegociate::MoveUp );
      }
        
      if (Manipulator(perpandiculars[i],_fsm).ripup(perpandicularActionFlags)) {
        switch( dislodgeCaged) {
          case LeftCaged:
            _event->setAxisHint( _event->getSegment()->getAxis() + _event->getSegment()->getPitch() );
            break;
          case RightCaged:
            _event->setAxisHint( _event->getSegment()->getAxis() - _event->getSegment()->getPitch() );
            break;
          case FullyCaged:
          // Force crossing the "same ripup" threshold to have the current track blacklisted.
            dataPp->setSameRipup( 11 );
            break;
        }
        continue;
      }

    // Cannot ripup the perpandicular, try to ripup it's neigbors.
      cdebug_log(159,0) << "Try to ripup neighbors." << endl;
      size_t begin;
      size_t end;
      track->getOverlapBounds( constraints, begin, end, _segment->getNet() );

      for ( ; (begin < end) ; begin++ ) {
        TrackElement* other = track->getSegment(begin);

        if (other->getNet() == _event->getSegment()->getNet()) continue;

        Interval otherCanonical ( other->getCanonicalInterval() );
        if (not otherCanonical.intersect(constraints)) continue;

      // Try to ripup conflicting neighbor.
        if (Manipulator(other,_fsm).canRipup()) {
          cdebug_log(159,0) << "  | Ripup: " << begin << " " << other << endl;
          _fsm.addAction( other, SegmentAction::OtherRipup );
        } else {
          cdebug_log(159,0) << "Aborted ripup of perpandiculars, fixed or blocked." << endl;
          cdebug_tabw(159,-1);
          return false;
        }
      }
    }

    if (nonPrefFounds) {
      cdebug_log(159,0) << "Some non-pref perpandiculars has been found." << endl;
      _fsm.addAction( _segment, SegmentAction::SelfRipup );
      cdebug_tabw(159,-1);
      return true;
    }

    if (cagedPerpandiculars and not placedPerpandiculars) {
      cdebug_log(159,0) << "Aborted ripup of perpandiculars, constraints are due to fixed/blockage." << endl;
      _fsm.addAction( _segment, SegmentAction::SelfRipup );
      cdebug_tabw(159,-1);
      return true;
    }

    if (_segment->isLocal() and not placedPerpandiculars) {
      cdebug_log(159,0) << "No placed perpandiculars, tight native constraints, place perpandiculars FIRST." << endl;
      for ( size_t i=0 ; i < perpandiculars.size() ; i++ ) {
        _fsm.addAction( perpandiculars[i], perpandicularActionFlags|SegmentAction::EventLevel4 );
      }
      parallelActionFlags &= ~SegmentAction::EventLevel4;
      _fsm.addAction( _segment, parallelActionFlags );
      cdebug_tabw(159,-1);
      return true;
    }

    RoutingPlane* plane    = Session::getKatanaEngine()->getRoutingPlaneByLayer(_segment->getLayer());
    size_t        tracksNb = 0;

    track = plane->getTrackByPosition(constraints.getVMin());

    if (track and (track->getAxis() < constraints.getVMin())) track = track->getNextTrack();
    for ( ; track && (track->getAxis() <= constraints.getVMax())
          ; track = track->getNextTrack(), tracksNb++ );

    if (_segment->isLocal() and (tracksNb < 2)) success = ripple();

    _fsm.addAction( _segment, parallelActionFlags );

    cdebug_tabw(159,-1);
    return success;
  }


  bool  Manipulator::relax ( Interval interval, uint32_t flags )
  {
    Session::toAxisInterval( interval, Session::getLayerDepth(_segment->getLayer())+1 );
    cdebug_log(159,0) << "Manipulator::relax() of: " << _segment << " " << interval << endl; 

    if (_segment->isFixed()) return false;
    if (not interval.intersect(_segment->getCanonicalInterval())) return false;
    if (not _data) return false;

    if (    _segment->isTerminal()
       and (_segment->getLayer() == Session::getRoutingGauge()->getRoutingLayer(1)) ) {
      if (interval.contains(_segment->base()->getAutoSource()->getX())) return false;
      if (interval.contains(_segment->base()->getAutoTarget()->getX())) return false;
    }

    cdebug_tabw(159,1);
    bool success = true;
    bool expand = _segment->isGlobal() and (flags&AllowExpand);
    cdebug_log(159,0) << "Expand:" << expand << endl;

    if (_gcells.size() < 2) {
      cerr << Bug( "relax() Cannot break %s,\n      only in %s."
                 , getString(_segment).c_str()
                 , getString(_gcells.gcellAt(0)).c_str()
                 ) << endl;
      cdebug_tabw(159,-1);
      return false;
    }

    uint32_t  depth = Session::getRoutingGauge()->getLayerDepth(_segment->getLayer());
    Interval  uside;
    size_t    dogLegCount  = 0;
    size_t    iminconflict = _gcells.size();
    size_t    imaxconflict = _gcells.size();
    size_t    igcell;

  // Look for closest enclosing min & max GCells indexes.
    for ( igcell=0 ; igcell<_gcells.size() ; igcell++ ) {
      uside = _gcells.gcellAt(igcell)->getSide(_segment->getDirection());
      cdebug_log(159,0) << "| " << igcell << " " << _gcells.gcellAt(igcell) << " uside: " << uside << endl;

      if (uside.contains(interval.getVMin())) {
        iminconflict = igcell;
        cdebug_log(159,0) << "> Min conflict: " << iminconflict << endl;
      }
      if (uside.contains(interval.getVMax())) {
        imaxconflict = igcell;
        cdebug_log(159,0) << "> Max conflict: " << imaxconflict << endl;
      }
    }

  // Expand min & max to enclose GCells of greatest or equal order
  // (i.e. less saturateds)
    bool minExpanded = false;
    bool maxExpanded = false;
    if (expand) {
      if (iminconflict < _gcells.size()) {
      //cdebug_log(159,0) << "Expand min" << endl;

        size_t imindensity = 0;
        for ( size_t iexpand=1 ; iexpand<iminconflict ; ++iexpand ) {
          if (not _segment->canDogleg(_gcells.gcellAt(iexpand),_gcells,Flags::AllowDoglegReuse)) continue;

          // cdebug_log(159,0) << "<GCell [" << iexpand << "]> Density "
          //             << "Density " << Session::getRoutingGauge()->getRoutingLayer(depth)->getName()
          //             << " min. dens.:" << _gcells.gcellAt(imindensity)->getDensity(depth)
          //             << " exp. dens.:" << _gcells.gcellAt(iexpand    )->getDensity(depth)
          //             << endl;

          if (_gcells.gcellAt(imindensity)->getDensity(depth) - _gcells.gcellAt(iexpand)->getDensity(depth) > 1e-3) {
            imindensity = iexpand;
          //cdebug_log(159,0) << "Accepted expand " << imindensity << endl;
          }
        }

        if (iminconflict != imindensity) minExpanded = true;
        iminconflict = (imindensity>0) ? imindensity : _gcells.size();
      }

      if (imaxconflict < _gcells.size()) {
      //cdebug_log(159,0) << "Expand max" << endl;

        size_t imindensity = imaxconflict;
        for ( size_t iexpand=imaxconflict+1 ; iexpand<_gcells.size() ; ++iexpand ) {
          if (not _segment->canDogleg(_gcells.gcellAt(iexpand),_gcells,Flags::AllowDoglegReuse)) continue;

          // cdebug_log(159,0) << "<GCell [" << iexpand << "]> Density "
          //             << Session::getRoutingGauge()->getRoutingLayer(depth)->getName()
          //             << " min. dens.:" << _gcells.gcellAt(imindensity)->getDensity(depth)
          //             << " exp. dens.:" << _gcells.gcellAt(iexpand    )->getDensity(depth)
          //             << endl;

          if (_gcells.gcellAt(imindensity)->getDensity(depth) - _gcells.gcellAt(iexpand)->getDensity(depth) > 1e-3) {
            imindensity = iexpand;
          //cdebug_log(159,0) << "Accepted expand " << imindensity << endl;
          }
        }
        
        if (imindensity != imaxconflict) maxExpanded = true;
        imaxconflict = (imindensity < _gcells.size()) ? imindensity : _gcells.size();
      }
    }
    cdebug_log(159,0) <<   "minExpanded:" << minExpanded << " (" << iminconflict
                << ") maxExpanded:" << maxExpanded << " (" << imaxconflict << ")" << endl;

  // Check for full enclosure.
    if (  ( (iminconflict == _gcells.size()) and (imaxconflict == _gcells.size()  ) )
       or ( (iminconflict ==  0)             and (imaxconflict == _gcells.size()-1) )) {
      cinfo << "[INFO] Manipulator::relax(): Segment fully enclosed in interval." << endl;
      cdebug_tabw(159,-1);
      return false;
    }

  // Suppress min/max if it's the first/last.
    if ((iminconflict < _gcells.size()) and (imaxconflict == _gcells.size()-1)) imaxconflict = _gcells.size();
    if ((imaxconflict < _gcells.size()) and (iminconflict == 0))                iminconflict = _gcells.size();

  // Compute number of doglegs and nature of the *first* dogleg.
  // (first can be min or max, second can only be max)
    bool firstDoglegIsMin = false;
    if (iminconflict < _gcells.size()) { dogLegCount++; firstDoglegIsMin = true; }
    if (imaxconflict < _gcells.size())   dogLegCount++;
    
    switch ( dogLegCount ) {
      case 2:
      // Compact only if the double dogleg is at beginning or end.
        if (iminconflict == imaxconflict) {
          if (iminconflict == 0) {
          // First dogleg is max.
            dogLegCount--;
          } else if (iminconflict == _gcells.size()-1) {
            dogLegCount--;
            firstDoglegIsMin = true;
          } else {
            dogLegCount--;
          }
        }
        break;
      case 1: break;
      case 0:
        cerr << Bug( "Manipulator::relax() Can't find a GCell suitable for making dogleg."
                   , getString(interval).c_str() ) << endl;
        cdebug_tabw(159,-1);
        return false;
    }

    cdebug_log(159,0) << "| Has to do " << dogLegCount << " doglegs." << endl;

  // Check of "min is less than one track close the edge" (while not expanded).
  // AND we are on the first GCell AND there's one dogleg only.
    if (not minExpanded and (iminconflict == 0) and (imaxconflict == _gcells.size())) {
      cdebug_log(159,0) << "Cannot break in first GCell only." << endl;
      cdebug_tabw(159,-1);
      return false;
    }

  // Check of "min is less than one track close the edge" (while not expanded).
    if ( /*not minExpanded and*/ (iminconflict > 0) and (iminconflict < _gcells.size()) ) {
      uside = _gcells.gcellAt(iminconflict-1)->getSide(_segment->getDirection());
      cdebug_log(159,0) << "GCell Edge Comparison (min): " << uside
                  << " vs. " << DbU::getValueString(interval.getVMin()) << endl;
    // Ugly: One lambda shrink.
      if (interval.getVMin()-DbU::lambda(1.0) <= uside.getVMax()) {
        cdebug_log(159,0) << "Using previous GCell." << endl;
        iminconflict--;
      }
    }

  // Check if there is only one dogleg AND it's the last one.
    if (not maxExpanded and (iminconflict == _gcells.size()) and (imaxconflict == _gcells.size()-1)) {
      cdebug_log(159,0) << "Cannot break in last GCell only." << endl;
      cdebug_tabw(159,-1);
      return false;
    }

  // Check of "max is less than one track close the edge" (while not expanded).
    if ((imaxconflict < _gcells.size()-1)) {
      uside = _gcells.gcellAt(imaxconflict+1)->getSide( _segment->getDirection() );
      cdebug_log(159,0) << "GCell Edge Comparison (max): " << uside
                  << " vs. " << DbU::getValueString(interval.getVMax()) << endl;
      if (interval.getVMax()+getPPitch() >= uside.getVMin()) {
        interval.inflate( 0, getPPitch() );
        cdebug_log(159,0) << "Using next GCell " << interval << endl;
        imaxconflict++;
      }
    }

    size_t ifirstDogleg  = _gcells.size();
    size_t isecondDogleg = _gcells.size();
    if (not firstDoglegIsMin) {
      ifirstDogleg = imaxconflict;
    } else {
      ifirstDogleg  = iminconflict;
      isecondDogleg = imaxconflict;
    }

  // Making first dogleg.
    cdebug_log(159,0) << "Making FIRST dogleg at " << ifirstDogleg << endl;
    TrackElement*     segment1     = NULL;
    TrackElement*     segment2     = NULL;
    Track*            track        = _segment->getTrack();
    Anabatic::GCell*  dogLegGCell  = _gcells.gcellAt  (ifirstDogleg);
    AutoSegment*      breakSegment = _gcells.segmentAt(ifirstDogleg);
    TrackElement*     dogleg       = NULL;
    DbU::Unit         doglegAxis;
    bool              doglegReuse1 = false;
    bool              doglegReuse2 = false;

  // Try to reuse existing dogleg if broken at either end.
    if (ifirstDogleg == 0)                dogleg = _segment->getSourceDogleg();
    if (ifirstDogleg == _gcells.size()-1) dogleg = _segment->getTargetDogleg();
    if (dogleg) {
      cdebug_log(159,0) << "Reusing dogleg." << endl;
      doglegReuse1 = true;
      segment1     = _segment;
    } else {
    // Try to create a new dogleg.
      if (not _segment->canDogleg(dogLegGCell,_gcells)) {
        cdebug_log(159,0) << "Cannot create FIRST dogleg." << endl;
        cdebug_tabw(159,-1);
        return false;
      }
      if (not _segment->makeDogleg( dogLegGCell, breakSegment, dogleg, segment1, Flags::NoFlags )) {
        cdebug_log(159,0) << "FIRST makeDogleg() call failed (BUG)." << endl;
        cdebug_tabw(159,-1);
        return false;
      }
    }

    if (firstDoglegIsMin) {
      if (minExpanded) {
        doglegAxis = dogLegGCell->getSide( _segment->getDirection() ).getCenter();
      //cdebug_log(159,0) << "MARK 1 doglegAxis: " << DbU::getValueString(doglegAxis) << endl;
      } else {
        doglegAxis = interval.getVMin() - getPPitch();
      //cdebug_log(159,0) << "MARK 2 doglegAxis: " << DbU::getValueString(doglegAxis) << endl;
      }
    } else {
      if (maxExpanded) {
        doglegAxis = dogLegGCell->getSide( _segment->getDirection() ).getVMin();
      //cdebug_log(159,0) << "MARK 3 doglegAxis: " << DbU::getValueString(doglegAxis) << endl;
      } else {
        doglegAxis = interval.getVMax() + getPPitch() - DbU::fromLambda(1.0);
      //cdebug_log(159,0) << "MARK 4 doglegAxis: " << DbU::getValueString(doglegAxis) << endl;
      }
    }
    if (doglegReuse1) _fsm.addAction( dogleg, SegmentAction::OtherRipup );
    else              dogleg->setAxis( doglegAxis );

  // If event is present, the dogleg is in the current RoutingSet.
    RoutingEvent* event = dogleg->getDataNegociate()->getRoutingEvent();
    if (event) {
      cdebug_log(159,0) << "Set Axis Hint: @" << DbU::getValueString(doglegAxis) << " " << dogleg << endl;
      event->setAxisHint( doglegAxis );
    } else {
      cdebug_log(159,0) << "Dogleg has no RoutingEvent yet." << endl;
    }

    if (dogLegCount > 1) {
      cdebug_log(159,0) << "Making SECOND dogleg at " << isecondDogleg
                        << " on " << segment1 << endl;
      
      dogleg       = NULL;
      dogLegGCell  = _gcells.gcellAt  (isecondDogleg);
      breakSegment = _gcells.segmentAt(isecondDogleg);

      if (ifirstDogleg == isecondDogleg) {
        cdebug_log(159,0) << "Double break in same GCell." << endl;
        segment1->setFlags( TElemSourceDogleg );
      }

      if (isecondDogleg == _gcells.size()-1) dogleg = segment1->getTargetDogleg();
      if (dogleg) {
        cdebug_log(159,0) << "Reusing dogleg." << endl;
        doglegReuse2 = true;
        segment2     = segment1;
      } else {
      // Try to create a new dogleg.
        if (not segment1->canDogleg(dogLegGCell,_gcells)) {
          cdebug_log(159,0) << "Cannot create SECOND dogleg." << endl;
          cdebug_tabw(159,-1);
          return false;
        }
        if (not segment1->makeDogleg( dogLegGCell, nullptr, dogleg, segment2, Flags::NoFlags )) {
          cdebug_log(159,0) << "SECOND makeDogleg() call failed (BUG)." << endl;
          cdebug_tabw(159,-1);
          return false;
        }
      }
      
      if (maxExpanded) {
        doglegAxis = dogLegGCell->getSide(segment1->getDirection()/*,false*/).getCenter();
      } else {
        doglegAxis = interval.getVMax() + getPPitch();
      }
      if (doglegReuse2) _fsm.addAction( dogleg, SegmentAction::OtherRipup );
      else              dogleg->setAxis( doglegAxis );

    // If event is present, the dogleg is in the current RoutingSet.
      RoutingEvent* event = dogleg->getDataNegociate()->getRoutingEvent();
      if (event) {
        cdebug_log(159,0) << "Set Axis Hint: @" << DbU::getValueString(doglegAxis) << " " << dogleg << endl;
        event->setAxisHint( doglegAxis );
      } else {
        cdebug_log(159,0) << "Dogleg has no RoutingEvent yet." << endl;
      }

    // This cases seems never to occurs.
      const vector<AutoSegment*>& doglegs = Session::getDoglegs();
      for ( size_t i=0 ; i<doglegs.size() ; i++ ) { 
        TrackElement* segment = Session::lookup(doglegs[i]);
        if (not segment->getTrack() and track) {
          cdebug_log(159,0) << "Direct Track insert of: " << segment << endl;
          Session::addInsertEvent( segment, track, track->getAxis() );
        }
      }
    }

    switch ( dogLegCount ) {
      case 1:
        if (not doglegReuse1) {
          if (firstDoglegIsMin)
            _segment->getDataNegociate()->setState( DataNegociate::RipupPerpandiculars, true );
          else
            segment1->getDataNegociate()->setState( DataNegociate::RipupPerpandiculars, true );
        }
        if ((flags & NoDoglegReuse) and (doglegReuse1 or doglegReuse2 ))
          success = false;
        break;
      case 2:
        if (not doglegReuse1)
          _segment->getDataNegociate()->setState( DataNegociate::RipupPerpandiculars, true );
        if ( not doglegReuse2 )
          segment2->getDataNegociate()->setState( DataNegociate::RipupPerpandiculars, true );
        break;
    }

    if (_segment->isLocal()) {
      cdebug_log(159,0) << "Reset state of: " << _segment << endl;
      _segment->getDataNegociate()->setState( DataNegociate::RipupPerpandiculars, true );
    } else {
      cdebug_log(159,0) << "No state reset: " << _segment << endl;
    }

    if ((not doglegReuse1) and segment1 and segment1->isLocal()) {
      cdebug_log(159,0) << "Reset state of: " << segment1 << endl;
      segment1->getDataNegociate()->setState( DataNegociate::RipupPerpandiculars, true );
    }

    if ((not doglegReuse2) and segment2 and segment2->isLocal()) {
      cdebug_log(159,0) << "Reset state of: " << segment2 << endl;
      segment2->getDataNegociate()->setState( DataNegociate::RipupPerpandiculars, true );
    }

    cdebug_tabw(159,-1);
    return success;
  }


  bool  Manipulator::relaxVH ( uint32_t flags )
  {
    cdebug_log(159,0) << "Manipulator::relaxVH() of: " << _segment << endl; 

    if (_segment->isFixed()) return false;
    if (not _data) return false;
    if (_segment->isTerminal()) return false;
    if (not _segment->isGlobal()) return false;
    if (_segment->getLayer() != Session::getRoutingGauge()->getRoutingLayer(1)) return false;

    cdebug_tabw(159,1);

    if (_gcells.size() < 2) {
      cerr << Bug( "relax() Cannot break %s,\n      only in %s."
                 , getString(_segment).c_str()
                 , getString(_gcells.gcellAt(0)).c_str()
                 ) << endl;
      cdebug_tabw(159,-1);
      return false;
    }

    GCell*       candidate    = _gcells.gcellAt  (1);
    AutoSegment* breakSegment = _gcells.segmentAt(1);
    cdebug_log(159,0) << "[1] WDensity[1]=" << _gcells.gcellAt(1)->getWDensity(1)
                      << " " << _gcells.gcellAt(1) << endl;
    for ( size_t i = 2; i+1 < _gcells.size() ; ++i ) {
      GCell* current = _gcells.gcellAt( i );
      cdebug_log(159,0) << "[" << i
                        << "] WDensity[1]=" << current->getWDensity(1)
                        <<  " WDensity[2]=" << current->getWDensity(2)
                        << " " << current << endl;
      if (current->getWDensity(1) < 0.7) {
        if (current->getWDensity(2) < candidate->getWDensity(2)) {
          candidate    = current;
          breakSegment = _gcells.segmentAt( i );
        }
      }
    }
    if (candidate->getWDensity(1) < 0.7) {
      TrackElement* dogleg   = nullptr;
      TrackElement* parallel = nullptr;
      cdebug_log(159,0) << "Making dogleg in " << candidate << endl;
      if (not _segment->canDogleg(candidate)) {
        cdebug_log(159,0) << "Cannot create dogleg." << endl;
        cdebug_tabw(159,-1);
        return false;
      }
      if (not _segment->makeDogleg( candidate, breakSegment, dogleg, parallel, Flags::NoFlags )) {
        cdebug_log(159,0) << "makeDogleg() call failed (BUG)." << endl;
        cerr << "makeDogleg() call failed (BUG)." << endl;
        cdebug_tabw(159,-1);
        return false;
      }
    } else
      return false;
    
    cdebug_tabw(159,-1);
    return true;
  }


  bool  Manipulator::insertInTrack ( size_t icost )
  {
    cdebug_log(159,1) << "Manipulator::insertInTrack(icost)" << endl;
    cdebug_log(159,0) << _segment << endl;

    bool success = true;

    for ( size_t itrack=0 ; success and (itrack<_segment->getTrackSpan()) ; ++itrack ) {
      success = success and _insertInTrack( icost, itrack );
    }

    if (success) {
      cdebug_log(159,0) << "Manipulator::insertInTrack() success" << endl;

      _fsm.setState ( SegmentFsm::OtherRipup );
      _fsm.addAction( _segment
                    , SegmentAction::SelfInsert|SegmentAction::MoveToAxis|SegmentAction::EventLevel4 
                    , _fsm.getCandidateAxis1(icost) );

#if THIS_IS_DISABLED
      uint32_t flags = 0;
      if (rightIntrication) flags |= RightAxisHint;
      if (leftIntrication ) flags |= LeftAxisHint;
      if (flags)
        Manipulator( _segment, _fsm ).shrinkToTrack( icost, flags, leftAxisHint, rightAxisHint );
#endif
    } else
      _fsm.clearActions();

    cdebug_tabw(159,-1);
    return success;
  }


  bool  Manipulator::_insertInTrack ( size_t icost, size_t itrack )
  {
    Track*              track            = _fsm.getTrack(icost,itrack);
    size_t              begin            = _fsm.getBegin(icost,itrack);
    size_t              end              = _fsm.getEnd  (icost,itrack);
    Net*                ownerNet         = _segment->getNet();
    Interval            toFree            (_segment->getCanonicalInterval());
  //Net*                ripupNet         = NULL;
    set<TrackElement*>  canonicals;
  //DbU::Unit           rightAxisHint    = 0;
  //DbU::Unit           leftAxisHint     = 0;
  //bool                leftIntrication  = false;
  //bool                rightIntrication = false;
    bool                success          = true;

    cdebug_log(159,1) << "Manipulator::_insertInTrack(icost,itrack) - " << toFree << endl;
    cdebug_log(159,0) << _segment << endl;

    for ( size_t i = begin ; success and (i < end) ; i++ ) {
      TrackElement* segment2 = track->getSegment(i);

      cdebug_log(159,0) << "* Looking // " << segment2 << endl;

      if ( segment2->getNet() == ownerNet  ) continue;
      if ( not toFree.intersect(segment2->getCanonicalInterval()) ) {
        cdebug_log(159,0) << "No intersection with: " << segment2->getCanonicalInterval() << endl;
        continue;
      }
      if (   segment2->isBlockage()
         or (segment2->isFixed()
            and not (segment2->isVertical() and Session::getKatanaEngine()->isChannelStyle()))) {
        cdebug_log(159,0) << "Overlap is blockage or fixed." << endl;
        success = false;
        continue;
      }
      // if ( segment2->getId() >= maxId ) {
      //   cdebug_log(159,0) << "Ovelap has an Id superior to AutoSegment::maxId:" << maxId << "." << endl;
      //   continue;
      // }
      // ripupNet = segment2->getNet();

      DataNegociate* data2 = segment2->getDataNegociate();
      if ( !data2 ) {
        cdebug_log(159,0) << "No DataNegociate, ignoring." << endl;
        continue;
      }

      if ( data2->getState() == DataNegociate::MaximumSlack ) {
        cdebug_log(159,0) << "At " << DataNegociate::getStateString(data2)
                    << " for " << segment2 << endl;
        success = false;
        continue;
      }

      bool shrinkLeft  = false;
      bool shrinkRight = false;

      if ( data2->getRightMinExtend() < toFree.getVMin() ) {
        cdebug_log(159,0) << "- Shrink right edge (push left) " << segment2 << endl;
        shrinkRight = true;
        TrackElement* rightNeighbor2 = track->getSegment(i+1);
        if ( rightNeighbor2 && (rightNeighbor2->getNet() == segment2->getNet()) ) {
          Interval interval1 = segment2->getCanonicalInterval();
          Interval interval2 = rightNeighbor2->getCanonicalInterval();

          if ( interval1.intersect(interval2) && (interval2.getVMax() > interval1.getVMax()) )
            shrinkLeft = true;
        }
      }

      if ( data2->getLeftMinExtend() > toFree.getVMax() ) {
        cdebug_log(159,0) << "- Shrink left edge (push right) " << segment2 << endl;
        shrinkLeft = true;
        if ( i > 0 ) {
          TrackElement* leftNeighbor2 = track->getSegment(i-1);
          if ( leftNeighbor2 && (leftNeighbor2->getNet() == segment2->getNet()) ) {
            Interval interval1 = segment2->getCanonicalInterval();
            Interval interval2 = leftNeighbor2->getCanonicalInterval();

            if ( interval1.intersect(interval2) && (interval2.getVMin() < interval1.getVMin()) )
              shrinkRight = true;
          }
        }
      }

      if ( _segment->isLocal() and segment2->isLocal() ) {
        if ( shrinkLeft and shrinkRight ) {
          Interval interval1 = segment2->getCanonicalInterval();
          if ( toFree.getCenter() < interval1.getCenter() ) shrinkRight = false;
          else shrinkLeft = false;
        }
      }

      cdebug_log(159,0) << "- Hard overlap/enclosure/shrink " << segment2 << endl;
    //if ( (_segment->isUnbreakable() or _segment->isStrap()) and segment2->isGlobal() ) continue;
      if ( (_segment->isStrap()) and segment2->isGlobal() ) continue;
#ifdef NEW_NONPREF_FEATURE
      if (segment2->isNonPref()) {
        cdebug_log(159,0) << "- Non-pref (perpandicular) move aside " << segment2 << endl;
        if (shrinkRight xor shrinkLeft) {
          if (shrinkRight) {
            if ( not (success=Manipulator(segment2,_fsm)
                     .ripup( SegmentAction::OtherRipupPerpandAndPushAside
                           , toFree.getVMin() - getPPitch()/2
                           )) )
              continue;
          }
          if (shrinkLeft) {
            cdebug_log(159,0) << "Move PP to right: "
                              << DbU::getValueString(toFree.getVMax()) << " + "
                              << DbU::getValueString(getPPitch()/2)
                              << endl;
            if ( not (success=Manipulator(segment2,_fsm)
                     .ripup( SegmentAction::OtherRipupPerpandAndPushAside
                           , toFree.getVMax() + getPPitch()/2
                           )) )
              continue;
          }
        }
      }
#endif
      
      if ( not (success = Manipulator(segment2,_fsm).ripup(SegmentAction::OtherRipup)) )
        continue;

      canonicals.clear ();
      for( TrackElement* segment3
              : segment2->getPerpandiculars().getSubSet(TrackElements_UniqCanonical(canonicals)) ) {
        DataNegociate* data3 = segment3->getDataNegociate();
        if (not data3) continue;

        RoutingEvent* event3 = data3->getRoutingEvent();
        if (not event3) continue;

        if (not toFree.intersect(event3->getConstraints())) {
          cdebug_log(159,0) << "  . " << segment3 << endl;
          continue;
        }

        cdebug_log(159,0) << "  | " << segment3 << endl;

        if (shrinkRight xor shrinkLeft) {
          if (shrinkRight) {
            if ( not (success=Manipulator(segment3,_fsm)
                     .ripup( SegmentAction::OtherRipupPerpandAndPushAside
                           , toFree.getVMin() - getPPitch()/2
                           )) )
              break;

            if (event3->getTracksFree() == 1) {
              cdebug_log(159,0) << "Potential left intrication with other perpandicular." << endl;
              if ( segment3->getAxis() == segment2->getTargetAxis() ) {
              //leftIntrication = true;
              //leftAxisHint    = segment3->getAxis();
              }
            }
          }
          if (shrinkLeft) {
            cdebug_log(159,0) << "Move PP to right: "
                              << DbU::getValueString(toFree.getVMax()) << " + "
                              << DbU::getValueString(getPPitch()/2)
                              << endl;
            if ( not (success=Manipulator(segment3,_fsm)
                     .ripup( SegmentAction::OtherRipupPerpandAndPushAside
                           , toFree.getVMax() + getPPitch()/2
                           )) )
              break;
            if (event3->getTracksFree() == 1) {
              cdebug_log(159,0) << "Potential right intrication with other perpandicular." << endl;
              if ( segment3->getAxis() == segment2->getSourceAxis() ) {
              //rightIntrication = true;
              //rightAxisHint    = segment3->getAxis();
              }
            }
          }
        } else {
          if ( not (success=Manipulator(segment3,_fsm).ripup( SegmentAction::OtherRipup
                                                            | SegmentAction::DecreaseRipup
                                                            | SegmentAction::EventLevel3 )) )
            break;
        }
      }
    }

    cdebug_tabw(159,-1);
    return success;
  }


  bool  Manipulator::forceToTrack ( size_t icost )
  {
    cdebug_log(159,1) << "Manipulator::forceToTrack(size_t)" << endl;
    cdebug_log(159,0) << _segment << endl;

    bool success = true;

    for ( size_t itrack=0 ; success and (itrack<_segment->getTrackSpan()) ; ++itrack ) {
      success = success and _forceToTrack( icost, itrack );
    }

    if (success) {
      _fsm.setState ( SegmentFsm::OtherRipup );
      _fsm.addAction( _segment
                    , SegmentAction::SelfInsert|SegmentAction::MoveToAxis
                    , _fsm.getCandidateAxis1(icost) );
    } else
      _fsm.clearActions();

    cdebug_tabw(159,-1);
    return success;
  }


  bool  Manipulator::_forceToTrack ( size_t icost, size_t itrack )
  {
    Track*              track      = _fsm.getTrack(icost,itrack);
    size_t              begin      = _fsm.getBegin(icost,itrack);
    size_t              end        = _fsm.getEnd  (icost,itrack);
    Net*                ownerNet   = _segment->getNet();
    Interval            toFree      (_segment->getCanonicalInterval());
  //Net*                ripupNet   = NULL;
    set<TrackElement*>  canonicals;
    bool                success    = true;

    toFree.inflate( -1 );
    cdebug_log(159,1) << "Manipulator::_forceToTrack(size_t) - " << toFree << endl;

    for ( size_t i=begin ; success and (i < end) ; ++i ) {
      TrackElement* segment2 = track->getSegment(i);

      cdebug_log(159,0) << "* Looking // " << segment2 << endl;

      if (segment2->getNet() == ownerNet) continue;
      Interval segCanon  = segment2->getCanonicalInterval();
      if (not toFree.intersect(segment2->getCanonicalInterval()))
        continue;
      cdebug_log(159,0) << "toFree   = " << toFree
                        << " [" << toFree.getVMin()
                        << " "  << toFree.getVMax() << "]" << endl;
      cdebug_log(159,0) << "segCanon = " << segCanon
                        << " [" << segCanon.getVMin()
                        << " "  << segCanon.getVMax() << "]" << endl;
      if (segment2->isFixed()) {
        success = false;
        continue;
      }
    //ripupNet = segment2->getNet();

      DataNegociate* data2 = segment2->getDataNegociate();
      if (not data2 ) {
        cdebug_log(159,0) << "No DataNegociate, ignoring." << endl;
        continue;
      }

      cdebug_log(159,0) << "- Forced ripup " << segment2 << endl;
      if (not (success=Manipulator(segment2,_fsm).ripup(SegmentAction::OtherRipup)))
        continue;

      canonicals.clear();
      for( TrackElement* segment3
             : segment2->getPerpandiculars().getSubSet(TrackElements_UniqCanonical(canonicals)) ) {
        DataNegociate* data3 = segment3->getDataNegociate();
        if (not data3) continue;

        RoutingEvent* event3 = data3->getRoutingEvent();
        if (not event3) continue;

        if (Manipulator(segment3,_fsm).canRipup())
          _fsm.addAction( segment3, SegmentAction::OtherRipup );
      }
    }

    cdebug_tabw(159,-1);
    return success;
  }


  bool  Manipulator::shrinkToTrack ( size_t icost, uint32_t flags, DbU::Unit leftAxisHint, DbU::Unit rightAxisHint )
  {
    cdebug_log(159,1) << "Manipulator::shrinkToTrack(size_t)" << endl;
    cdebug_log(159,0) << _segment << endl;

    bool success = true;

    for ( size_t itrack=0 ; success and (itrack<_segment->getTrackSpan()) ; ++itrack ) {
      success = success and _shrinkToTrack( icost, itrack, flags, leftAxisHint, rightAxisHint );
    }

    cdebug_tabw(159,-1);
    return success;
  }


  bool  Manipulator::_shrinkToTrack ( size_t icost, size_t itrack, uint32_t flags, DbU::Unit leftAxisHint, DbU::Unit rightAxisHint )
  {
#if THIS_IS_DISABLED
    Track*              track       = _fsm.getTrack(icost,itrack);
    size_t              begin       = _fsm.getBegin(icost,itrack);
    size_t              end         = _fsm.getEnd  (icost,itrack);
    Net*                ownerNet    = _segment->getNet();
    set<TrackElement*>  canonicals;
    bool                success     = true;
    DbU::Unit           leftExtend  = _segment->getSourceU() + Session::getExtensionCap(getLayer());
    DbU::Unit           rightExtend = _segment->getSourceU() - Session::getExtensionCap(getLayer());

    cdebug_log(159,0) << "Manipulator::shrinkToTrack()" << endl;

    if (_segment->isLocal()) return false;
    Interval  shrunkFree = _segment->base()->getMinSpanU();

    cdebug_log(159,0) << "* " << shrunkFree << endl;

    for ( size_t i = begin ; success and (i < end) ; ++i ) {
      TrackElement* segment2 = track->getSegment(i);

      cdebug_log(159,0) << "* Looking // " << segment2 << endl;

      if (segment2->getNet() == ownerNet) continue;
      if (segment2->isFixed()) { success = false; continue; }
      if (not shrunkFree.intersect(segment2->getCanonicalInterval())) continue;

      success = false;
    }

    if (success) {
      set<TrackElement*>           perpandiculars;
      set<TrackElement*>::iterator iperpand;

      DbU::Unit axisHint;
      if (not (flags & LeftAxisHint )) leftAxisHint  = shrunkFree.getCenter();
      if (not (flags & RightAxisHint)) rightAxisHint = shrunkFree.getCenter();

      _segment->getPerpandicularsBound( perpandiculars );
      for ( iperpand = perpandiculars.begin() ; iperpand != perpandiculars.end() ; ++iperpand ) {
        DataNegociate* data2 = (*iperpand)->getDataNegociate();
        if (data2) {
          cdebug_log(159,0) << "| perpandicular bound:" << *iperpand << endl;
          success = Manipulator(*iperpand,_fsm).ripup( SegmentAction::SelfRipupPerpandWithAxisHint );
          if (success) {
            if      ((*iperpand)->getAxis() == leftExtend ) axisHint = leftAxisHint;
            else if ((*iperpand)->getAxis() == rightExtend) axisHint = rightAxisHint;
            else {
              cinfo << "[INFO] Bound Axis is neither left nor right\n      " << (*iperpand) << endl;
              axisHint = shrunkFree.getCenter();
            }

            _fsm.getActions()[_fsm.getActions().size()-1].setAxisHint( axisHint );
          }
        }
      }

      _fsm.addAction( _segment, SegmentAction::SelfInsert );
      _fsm.setState ( SegmentFsm::OtherRipup );

      cdebug_log(159,0) << "Successful shrinkToTrack." << endl;
      return true;
    }
#endif

    return false;
  }


  bool  Manipulator::forceOverLocals ()
  {
    cdebug_log(159,1) << "Manipulator::forceOverLocals()" << endl;

    vector<TrackCost*>& costs = _fsm.getCosts();
    size_t itrack = 0;
    for ( ; itrack<costs.size() ; ++itrack ) {
      cdebug_log(159,0) << "Trying itrack:" << itrack << endl;

      if (  costs[itrack]->isFixed()
         or costs[itrack]->isBlockage()
         or costs[itrack]->isInfiniteOrSpanRp()
         or costs[itrack]->isOverlapGlobal() )
        continue;

      bool      success    = true;
      Track*    track      = _fsm.getTrack(itrack);
      size_t    begin      = _fsm.getBegin(itrack);
      size_t    end        = _fsm.getEnd  (itrack);
      Net*      ownerNet   = _segment->getNet();
      Interval  toFree      (_segment->getCanonicalInterval());
      
      for ( size_t i = begin ; success and (i < end) ; i++ ) {
        TrackElement* segment2 = track->getSegment(i);

        cdebug_log(159,0) << "* Looking // " << segment2 << endl;

        if ( segment2->getNet() == ownerNet  ) continue;
        if ( not toFree.intersect(segment2->getCanonicalInterval()) ) continue;
        if ( segment2->isFixed() ) {
          success = false;
          continue;
        }

        DataNegociate* data2 = segment2->getDataNegociate();
        if ( not data2 ) {
          cdebug_log(159,0) << "No DataNegociate, ignoring." << endl;
          success = false;
          continue;
        }

        cdebug_log(159,0) << "- Forced ripup " << segment2 << endl;
        if ( not (success=Manipulator(segment2,_fsm).ripup(SegmentAction::OtherRipup)) ) {
          continue;
        }
      }

      if (success) {
        _fsm.setState ( SegmentFsm::OtherRipup );
        _fsm.addAction( _segment
                      , SegmentAction::SelfInsert|SegmentAction::MoveToAxis
                      , _fsm.getCandidateAxis1(itrack)
                      );
        break;
      }
    }

    cdebug_tabw(159,-1);
    return (itrack < costs.size());
  }


  bool  Manipulator::slacken ( Flags flags )
  {
    cdebug_log(159,0) << "Manipulator::slacken() " << _segment << endl; 

    if (    _segment->isFixed   ()) return false;
    if (not _segment->canSlacken()) return false;

    return _segment->slacken( flags );
  }


  bool  Manipulator::ripple ()
  {
    cdebug_log(159,0) << "Manipulator::ripple() from " << _segment << endl; 

  //if (not _segment->canRipple()) return false;
    if (not _segment->isLocal()) return false;

    Net*          net   = _segment->getNet();
    Interval      uside = _segment->base()->getAutoSource()->getGCell()->getSide ( Anabatic::perpandicularTo(_segment->getDirection())/*, false*/ );
    RoutingPlane* plane = Session::getKatanaEngine()->getRoutingPlaneByLayer(_segment->getLayer());
    if (_segment->isNonPref()) {
      plane = Session::getKatanaEngine()->getRoutingPlaneByIndex( plane->getDepth()+1 );
      if (not plane) return false;
    }

    cdebug_tabw(159,1);
    for ( Track* track : Tracks_Range::get(plane,uside)) {
      size_t begin;
      size_t end;

      track->getOverlapBounds( _segment->getCanonicalInterval(), begin, end, _segment->getNet() );
      for ( ; begin < end ; begin++ ) {
        TrackElement* other = track->getSegment(begin);
        cdebug_log(159,0) << "| " << other << endl;

        if (other->getNet() == net) continue;
        if (not other->canRipple()) continue;

        DataNegociate* otherData = other->getDataNegociate();
        if (not otherData) continue;

        DbU::Unit     shiftedAxisHint;
        RoutingEvent* otherEvent = otherData->getRoutingEvent();

        if (other->getAxis() < _segment->getAxis()) {
        // Ugly: routing pitch.
          shiftedAxisHint = otherEvent->getAxisHint() - getPitch();
          if (shiftedAxisHint < uside.getVMin())
            shiftedAxisHint = uside.getVMin();
        } else {
        // Ugly: routing pitch.
          shiftedAxisHint = otherEvent->getAxisHint() + getPitch();
          if (shiftedAxisHint > uside.getVMax())
            shiftedAxisHint = uside.getVMax();
        }

        otherEvent->setAxisHint( shiftedAxisHint );
        _fsm.addAction( other, SegmentAction::OtherRipup );
      }
    }
    cdebug_tabw(159,-1);

    return true;
  }


  bool  Manipulator::pivotUp ()
  {
    cdebug_log(159,0) << "Manipulator::pivotUp() " << _segment << endl; 
    return false;

    if (_segment->isFixed()) return false;
    if (_segment->isStrap()) return false;

    float reserve = (_segment->isLocal()) ? 0.5 : 1.0;
    if (not _segment->canMoveUp(reserve)) return false;

  //reprocessParallels();
    bool success = _segment->moveUp( Flags::NoFlags );
    return success;
  }


  bool  Manipulator::pivotDown ()
  {
    cdebug_log(159,0) << "Manipulator::pivotDown() " << _segment << endl; 
    return false;

    if (    _segment->isFixed () ) return false;
    if (    _segment->isStrap () ) return false;
    if (not _segment->canPivotDown(2.0,Flags::NoFlags)) return false;

    return _segment->moveDown( Flags::NoFlags );
  }


  bool  Manipulator::moveUp ( uint32_t flags )
  {
    cdebug_log(159,0) << "Manipulator::moveUp() " << _segment << endl; 
    if (_segment->isNonPref()) {
      _segment->promoteToPref();
      return true;
    }

    Flags kflags = Flags::WithPerpands|Flags::WithNeighbors|Flags::AllAbove;
    kflags |= (flags & AllowLocalMoveUp   ) ? Flags::AllowLocal     : Flags::NoFlags;
    kflags |= (flags & AllowTerminalMoveUp) ? Flags::AllowTerminal  : Flags::NoFlags;
    kflags |= (flags & IgnoreContacts     ) ? Flags::IgnoreContacts : Flags::NoFlags;
    Flags kUpFlags = (flags & IgnoreLowUpDensity) ? Flags::NoFlags : Flags::CheckLowDensity;

    float reserve = Session::getMoveUpReserve();
    if (_segment->base() and (_segment->base()->getRpDistance() > 2)) reserve = 1.0;
    if (_segment->getLength() > getLongWireUpThreshold1()*getPitch()) reserve = getLongWireUpReserve1();
    if (Session::getConfiguration()->isVH() and (_segment->getDepth() < 3)) reserve = 1.5;

    if (_segment->isFixed()) return false;
    if (not (flags & AllowLocalMoveUp)) {
      if (_segment->isLocal()) {
        if (not _segment->canPivotUp(1.0,kflags)) return false;
      } else {
        if (_segment->getLength() < 30*getPitch()) {
          if (Session::getConfiguration()->isVH()) kflags |=  Flags::IgnoreContacts;
          else                                     kflags &= ~Flags::IgnoreContacts;
          if (not (flags & AllowShortPivotUp)) return false;
          if (not _segment->canPivotUp(1.0,kflags|kUpFlags)) return false;
        } else
          if (not _segment->canMoveUp(reserve,kflags|kUpFlags)) return false;
      }
    } else {
      if (not _segment->canMoveUp(1.0,kflags)) return false;
    }

  //reprocessParallels();
    bool success = _segment->moveUp( kflags|Flags::Propagate );

    _fsm.addAction ( _segment, SegmentAction::OtherRipup );
    return success;
  }


  bool  Manipulator::makeDogleg ()
  {
    cdebug_log(159,1) << "Manipulator::makeDogleg() " << _segment << endl; 

    if (    _segment->isFixed()) { cdebug_tabw(159,-1); return false; }
    if (not _segment->isLocal()) { cdebug_tabw(159,-1); return false; }
    if (_segment->getLength() < 5*getPitch()) { cdebug_tabw(159,-1); return false; }

    if (_fsm.getCosts().size()) {
      Track*    track    = _fsm.getTrack(0);
      size_t    begin    = _fsm.getBegin(0);
      size_t    end      = _fsm.getEnd  (0);
      Net*      ownerNet = _segment->getNet();
      Interval  toFree    (_segment->getCanonicalInterval());
      Interval  overlap;

      for ( size_t i=begin ; i<end ; ++i ) {
        TrackElement* segment2 = track->getSegment(i);

        cdebug_log(159,0) << "* Looking // " << segment2 << endl;

        if (    segment2->getNet() == ownerNet) continue;
        if (not toFree.intersect(segment2->getCanonicalInterval())) continue;

        if (overlap.isEmpty())
          overlap = segment2->getCanonicalInterval();
        else
          overlap.merge( segment2->getCanonicalInterval() );
      }

      if (not overlap.isEmpty() and makeDogleg(overlap)) { cdebug_tabw(159,-1); return true; }
    }

    if (not _segment->canDogleg()) { cdebug_tabw(159,-1); return false; }
    _segment->makeDogleg();

    cdebug_tabw(159,-1);
    return true;
  }


  bool  Manipulator::makeDogleg ( Interval overlap, Flags flags )
  {
    cdebug_log(159,1) << "Manipulator::makeDogleg(Interval) " << _segment << endl; 
    cdebug_log(159,0) << overlap << endl;

    if (    _segment->isFixed  ()       ) { cdebug_tabw(159,-1); return false; }
    if (not _segment->canDogleg(overlap)) { cdebug_tabw(159,-1); return false; }

    TrackElement* dogleg   = NULL;
    TrackElement* parallel = NULL;
    _segment->makeDogleg( overlap, dogleg, parallel, flags );
    if (dogleg) {
      cdebug_log(159,0) << "Manipulator::makeDogleg(Interval) - Push dogleg to the "
                  << ((flags&Flags::DoglegOnLeft)?"left":"right") << endl;
      if (flags & Flags::ShortDogleg)
        Session::addShortDogleg( _segment, parallel );
      
      if (_segment->isTerminal()) {
        Anabatic::AutoContact* contact =
          (flags&Flags::DoglegOnLeft) ? _segment->base()->getAutoSource()
                                      : _segment->base()->getAutoTarget();
        DbU::Unit     axisHint = (_segment->isHorizontal()) ? contact->getX() : contact->getY();
        RoutingEvent* event    = dogleg->getDataNegociate()->getRoutingEvent();
        if (event) {
          event->setAxisHint    ( axisHint );
          event->setForcedToHint( true );
          cdebug_log(159,0) << "Forced to axis hint @" << DbU::getValueString(axisHint) << endl;
        }
      }
      cdebug_tabw(159,-1);
      return true;
    }

    cdebug_tabw(159,-1);
    return false;
  }


  bool  Manipulator::makeDogleg ( DbU::Unit position )
  {
    cdebug_log(159,0) << "Manipulator::makeDogleg(position) " << _segment << endl; 
    cdebug_log(159,0) << "Breaking position: " << DbU::getValueString(position) << endl;

    if (_segment->isFixed()) return false;

    size_t igcell = 0;
    for ( ; igcell<_gcells.size() ; igcell++ ) {
      if (_gcells.gcellAt(igcell)->getSide(_segment->getDirection()).contains(position))
        break;
    }
    if (igcell == _gcells.size()) return false;
    if (_gcells.gcellAt(igcell)->isDevice()) {
      if      (igcell > 0)                --igcell;
      else if (igcell < _gcells.size()-1) ++igcell;
      else return false;
    }
    
    if (not _segment->canDogleg(_gcells.gcellAt(igcell),_gcells)) return false;

    TrackElement* dogleg   = nullptr;
    TrackElement* parallel = nullptr;
    _segment->makeDogleg( _gcells.gcellAt  (igcell)
                        , _gcells.segmentAt(igcell)
                        , dogleg
                        , parallel
                        , Flags::NoFlags );
    return (dogleg != NULL);
  }


  bool  Manipulator::minimize ()
  {
    cdebug_log(159,0) << "Manipulator::minimize() " << _segment << endl; 

    if (_segment->isFixed()) return false;
    if (not _event->canMinimize()) return false;
    if (_segment->isNonPref()) {
      cdebug_log(159,0) << "| Non-pref case." << endl; 
      AutoContact* term = _segment->base()->getAutoSource();
      AutoContact* turn = _segment->base()->getAutoTarget();
      if (not term) {
        std::swap( term, turn );
        if (not term) return true;
      }
      DbU::Unit axisHint = (_segment->isHorizontal()) ? term->getX() : term->getY();
      for ( TrackElement* perpandicular : _segment->getPerpandiculars() )
        _fsm.addAction( perpandicular, SegmentAction::SelfRipupPerpandWithAxisHint, axisHint );
      _event->setMinimized();
      cdebug_log(159,0) << "| Minimized." << endl; 
      return true;
    }

    DataNegociate* data    = getSegment()->getDataNegociate();
    DbU::Unit      minSpan = DbU::Max;
    DbU::Unit      maxSpan = DbU::Min;
    DbU::Unit      promoteLength = 10 * _segment->getPitch();
    AutoContact*   turn    = nullptr;
    Interval       punctualSpan      ( false );
    Interval       turnSpan          ( false );
    bool           isSourceTerminal  = false;
    bool           isTargetTerminal  = false;
    bool           isTrappedTerminal = false;
    bool           isMinimize        = (getData()->getState() >= DataNegociate::Minimize);

    if (   (_fsm.getCosts().size() == 1)
       and not getSegment()->isNonPref()
       and _fsm.getCost(0)->isOverlapSpanRp()
       and (getSegment()->base()->getRpDistance() == 0)
       and (data->getRipupCount() == 1)) {
    //cerr << "TRAPPED terminal " << getSegment() << endl;
      isTrappedTerminal = true;
    }

    if (_segment->base()->getAutoSource()->getAnchor()) {
      cdebug_log(159,0) << "  | " << _segment->base()->getAutoSource() << endl;
      Interval constraints ( _segment->base()->getAutoSource()->getUConstraints
                                                                  (_segment->getDirection()) );
      cdebug_log(159,0) << "  | Source constraints: " << constraints << endl;

      minSpan = min( minSpan, constraints.getVMax() );
      maxSpan = max( maxSpan, constraints.getVMin() );
      punctualSpan.intersection( constraints );
      isSourceTerminal = true;
    }

    if (_segment->base()->getAutoTarget()->getAnchor()) {
      cdebug_log(159,0) << "  | " << _segment->base()->getAutoTarget() << endl;
      Interval constraints ( _segment->base()->getAutoTarget()->getUConstraints
                                                                  (_segment->getDirection()) );
      cdebug_log(159,0) << "  | Target constraints: " << constraints << endl;

      minSpan = min( minSpan, constraints.getVMax() );
      maxSpan = max( maxSpan, constraints.getVMin() );
      punctualSpan.intersection( constraints );
      isTargetTerminal = true;
    }

    if (isTrappedTerminal and (isSourceTerminal xor isTargetTerminal)) {
      turn = (_segment->base()->getAutoSource()->getAnchor())
               ? _segment->base()->getAutoTarget()
               : _segment->base()->getAutoSource();
      turnSpan = turn->getUConstraints( _segment->getDirection() );
      cdebug_log(159,0) << "  | Turn constraints: " << turnSpan << endl;
    }

    const vector<TrackElement*>& perpandiculars = _event->getPerpandiculars();
    for ( size_t i=0 ; i<perpandiculars.size() ; i++ ) {
      DataNegociate* dataPp = perpandiculars[i]->getDataNegociate();
      if (not dataPp) continue;

      cdebug_log(159,0) << "  | " << perpandiculars[i] << endl;

      RoutingEvent* eventPp = dataPp->getRoutingEvent();
      if (not eventPp) continue;

      if (perpandiculars[i]->canPromoteToPref(Flags::IgnoreRipupState)) {
        Flags         flags    = Flags::NoFlags;
        AutoContact*  terminal = nullptr;
        TrackElement* parallel = Session::lookup( perpandiculars[i]->base()->getNonPrefPerpand( terminal, flags ));
        if (parallel
           and (isMinimize or (parallel->getLength() < promoteLength))
           and (parallel->getBreakLevel() < 2)) {
          parallel->makeDogleg( terminal->getGCell(), nullptr, Flags::NoFlags );
          return true;
        }
      }

      cdebug_log(159,0) << "  | Constraints: " << eventPp->getConstraints() << endl;

      minSpan = min( minSpan, eventPp->getConstraints().getVMax() );
      maxSpan = max( maxSpan, eventPp->getConstraints().getVMin() );
      punctualSpan.intersection( eventPp->getConstraints() );
    }
    if (minSpan > maxSpan) swap( minSpan, maxSpan );

    cdebug_log(159,0) << "punctualSpan: " << punctualSpan
                      << " min/max span: [" << DbU::getValueString(minSpan)
                      <<                ":" << DbU::getValueString(maxSpan) << "]"
                      << " long: ["         << minSpan
                      <<                ":" << maxSpan << "]" << endl;

    vector<Interval> holes;
    for ( size_t itrack=0 ; itrack<_fsm.getCosts().size() ; itrack++ ) {
      size_t  begin = _fsm.getBegin(itrack);
      size_t  end   = _fsm.getEnd  (itrack);
      Track*  track = _fsm.getTrack(itrack);

      if (end < track->getSize()) end++;

      cdebug_log(159,0) << "Looking for holes in " << _fsm.getCost(itrack) << endl;

      TrackElement* otherPrevious = NULL;
    // ToDo: Manage disjoint but subsequent segment of a Net.
    //       (currently, that hole will not be found).
      for ( ; begin < end ; begin++ ) {
        TrackElement* otherSegment = track->getSegment(begin);
        if (otherSegment->getNet() == _segment->getNet()) continue;
        if (not otherPrevious) {
          holes.push_back( Interval(track->getMin()
                                   ,otherSegment->getSourceU()) );
          cdebug_log(159,0) << "| First hole: " << holes.back() << " " << otherSegment << endl;
        } else {
          if (otherSegment->getNet() == otherPrevious->getNet()) continue;

          holes.push_back( Interval(otherPrevious->getTargetU()
                                   ,otherSegment ->getSourceU()) );
          cdebug_log(159,0) << "| Found hole: " << holes.back()
                      << " " << otherPrevious << " <-> " << " " << otherSegment << endl;
        }
        otherPrevious = otherSegment;
      }
    }

    if (holes.empty()) {
      cdebug_log(159,0) << "No holes found to minimize into." << endl;
      return false;
    }

    Interval  currentSpan = _segment->getCanonicalInterval();
    Interval  biggestHole;
    for ( size_t i=0 ; i<holes.size() ; i++ ) {
      if ( currentSpan.getIntersection(holes[i]   ).getSize()
         > currentSpan.getIntersection(biggestHole).getSize() )
        biggestHole = holes[i];
    }

    DbU::Unit axisHint = 0;
    if (not punctualSpan.isEmpty()) {
      bool success = false;

      if (biggestHole.intersect(punctualSpan)) {
        cdebug_log(159,0) << "Go as punctual into biggest hole: " << biggestHole << endl;
        DbU::Unit freeLeft     = punctualSpan.getVMin() - biggestHole .getVMin();
        DbU::Unit freeRight    = biggestHole .getVMax() - punctualSpan.getVMax();
        Interval  ppConstraint = biggestHole.getIntersection( turnSpan );
        if (turn) {
          if (freeLeft >= freeRight) {
            cdebug_log(159,0) << "Push left" << endl;
            turn->setUConstraints( _segment->getDirection(), ppConstraint.getVMin(), punctualSpan.getCenter() );
            axisHint = ppConstraint.getVMin() + freeLeft/2;
          } else {
            cdebug_log(159,0) << "Push right" << endl;
            turn->setUConstraints( _segment->getDirection(), punctualSpan.getCenter(), ppConstraint.getVMax() );
            axisHint = ppConstraint.getVMax() - freeRight/2;
          }
        } else {
          axisHint = biggestHole.intersection(punctualSpan).getCenter();
        }
        success = true;

      } else {
        for ( size_t i=0 ; i<holes.size() ; i++ ) {
          cdebug_log(159,0) << "Trying secondary hole: " << holes[i] << endl;
          if (holes[i].intersect(punctualSpan)) {
            biggestHole = holes[i];
            axisHint = biggestHole.intersection(punctualSpan).getCenter();
            cdebug_log(159,0) << "Go as punctual into secondary hole: " << biggestHole << endl;
            success = true;
          }
        }
      }

      if (not success) {
        cdebug_log(159,0) << "No suitable hole found." << endl;
        return false;
      }
    } else {
      biggestHole.intersection( Interval(minSpan,maxSpan) );
      if (biggestHole.isEmpty()) {
        cdebug_log(159,0) << "Biggest hole is empty (under span ["
                    << DbU::getValueString(minSpan) << " "
                    << DbU::getValueString(maxSpan) << "])" << endl;
        return false;
      } else {
        cdebug_log(159,0) << "Go into biggest hole: " << biggestHole << endl;
        axisHint = biggestHole.getCenter();
      }
    }

    cdebug_log(159,0) << "Axis Hint: " << DbU::getValueString(axisHint) << endl;

    for ( size_t i=0 ; i<perpandiculars.size() ; i++ ) {
      DataNegociate* dataPp = perpandiculars[i]->getDataNegociate();
      if (not dataPp) continue;

      cdebug_log(159,0) << "  | " << perpandiculars[i] << endl;

      RoutingEvent* eventPp = dataPp->getRoutingEvent();
      if (not eventPp) continue;

      _fsm.addAction( perpandiculars[i], SegmentAction::SelfRipupPerpandWithAxisHint, axisHint );
    }

    _event->setMinimized();

    return true;
  }


  bool  Manipulator::dragMinimize ()
  {
    cdebug_log(159,1) << "Manipulator::dragMinimize() " << _segment << endl; 

    if (_segment->isFixed())    { cdebug_tabw(159,-1); return false; }
    if (not _segment->isDrag()) { cdebug_tabw(159,-1); return false; }

    Interval termConstraints;

    if (_segment->base()->getAutoSource()->canDrag()) {
      cdebug_log(159,0) << _segment->base()->getAutoSource() << endl;
      termConstraints = _segment->base()->getAutoSource()->getUConstraints( _segment->getDirection() );
      cdebug_log(159,0) << "Terminal Constraints (source): " << termConstraints << endl;
    }
    if (_segment->base()->getAutoTarget()->canDrag()) {
      cdebug_log(159,0) << _segment->base()->getAutoTarget() << endl;
      termConstraints = _segment->base()->getAutoTarget()->getUConstraints( _segment->getDirection() );
      cdebug_log(159,0) << "Terminal Constraints (target): " << termConstraints << endl;
    }

    if (_fsm.getCosts().size() == 0) {
      cerr << Error( "Manipulator::dragMinimize(): The segment cannot be put in any track.\n"
                     "        On: %s"
                   , getString(_segment).c_str()
                   ) << endl;
      cdebug_tabw(159,-1);
      return false;
    }

    if (_fsm.getCosts().size() > 1)
      cerr << Error( "Manipulator::dragMinimize(): The segment can be put in more than one track (%d).\n"
                     "        On: %s"
                   , _fsm.getCosts().size()
                   , getString(_segment).c_str()
                   ) << endl;

    size_t     begin    = _fsm.getBegin( 0 );
    size_t     end      = _fsm.getEnd  ( 0 );
    Track*     track    = _fsm.getTrack( 0 );
    DbU::Unit  axisHint = 0;

#if DISABLED
    if (termConstraints.getSize() < _segment->getPPitch()*2) {
      cdebug_log(159,0) << "Constraints less than two perpandicular pitches, lock." << endl;

      for ( ; begin < end ; ++begin ) {
        cdebug_log(159,0) << "| Ripup:" << track->getSegment(begin) << endl;
        _fsm.addAction( track->getSegment(begin), SegmentAction::OtherRipup );
      }
      _fsm.addAction( _segment, SegmentAction::SelfLock );

      cdebug_tabw(159,-1);
      return true;
    }
#endif

    for ( ; begin < end ; ++begin ) {
      TrackElement* conflict = track->getSegment(begin);
      if (conflict->getCanonicalInterval().intersect( _segment->getCanonicalInterval() )) break; 
    }

    if (begin == end) {
      axisHint = termConstraints.getCenter();
      cdebug_log(159,0) << "No conflict under canonical interval (?) use terminal center." << endl;
      cdebug_log(159,0) << "term: " << termConstraints << " center:" << DbU::getValueString(axisHint) << endl;
    } else {
      Interval previousFree = track->getPreviousFree( begin, _segment->getNet() );
      if (previousFree.intersect(termConstraints))
        axisHint = previousFree.getCenter();
      else {
        Interval nextFree = track->getNextFree( end, _segment->getNet() );
        if (nextFree.intersect(termConstraints)) {
          axisHint = nextFree.getCenter();
        } else {
          cdebug_log(159,0) << "Neither previous free nor next free can be used." << endl;
          cdebug_log(159,0) << "| previous:" << previousFree << endl;
          cdebug_log(159,0) << "| next:    " << nextFree << endl;
          cdebug_tabw(159,-1);
          return false;
        }
      }
    }

    cdebug_log(159,0) << "Axis Hint: " << DbU::getValueString(axisHint) << endl;

    const vector<TrackElement*>& perpandiculars = _event->getPerpandiculars();
    for ( size_t i=0 ; i<perpandiculars.size() ; i++ ) {
      DataNegociate* data2 = perpandiculars[i]->getDataNegociate();
      if (not data2) continue;

      cdebug_log(159,0) << "  | " << perpandiculars[i] << endl;

      RoutingEvent* event2 = data2->getRoutingEvent();
      if (not event2) continue;

      _fsm.addAction( perpandiculars[i], SegmentAction::SelfRipupPerpandWithAxisHint, axisHint );
    }

  //_fsm.addAction( _segment, SegmentAction::SelfRipup|SegmentAction::EventLevel3 );

    _event->setMinimized();

    cdebug_tabw(159,-1);
    return true;
  }


  void  Manipulator::reprocessParallels ()
  {
    cdebug_log(159,0) << "Manipulator::reprocessParallels() " << _segment << endl; 

  //if (_event->getPerpandiculars().size() > 2) return;

    unsigned int rpDistance = _segment->base()->getRpDistance();

    const vector<TrackElement*>& perpandiculars = _event->getPerpandiculars();
    for ( size_t iperpand=0 ; iperpand<perpandiculars.size() ; iperpand++ ) {
      TrackElement*  perpandicular = perpandiculars[iperpand];
      DataNegociate* data          = perpandicular->getDataNegociate();

      if (perpandicular->isFixed()) continue;
      if (not data) continue;
      if (not perpandicular->getTrack()) continue;
      if (perpandicular->base()->getRpDistance() > rpDistance) continue; 
      if (not Manipulator(perpandicular,_fsm).canRipup()
         or (data->getState() >= DataNegociate::MaximumSlack)) continue;

      _fsm.addAction( perpandicular, SegmentAction::SelfRipupPerpand );

      const vector<TrackElement*>& parallels = data->getRoutingEvent()->getPerpandiculars();
      for ( size_t iparallel=0 ; iparallel<parallels.size() ; iparallel++ ) {
        TrackElement*  parallel = parallels[iparallel];
        DataNegociate* data     = parallel->getDataNegociate();

        if (parallel->isFixed()) continue;
        if (not data) continue;
        if (not parallel->getTrack()) continue;
        if (parallel->base()->getRpDistance() > rpDistance) continue; 
        if (not Manipulator(parallel,_fsm).canRipup()
           or (data->getState() >= DataNegociate::MaximumSlack)) continue;
        
        _fsm.addAction( parallel, SegmentAction::SelfRipupPerpand );
      }
    }
  }

  void  Manipulator::reprocessPerpandiculars ()
  {
    if ( _event->getAxisHistory() == _event->getAxisHint() ) return;

    bool moveLeft = (_event->getAxisHistory() > _event->getAxisHint());

    const vector<TrackElement*>& perpandiculars = _event->getPerpandiculars();
    for ( size_t iperpand=0 ; iperpand<perpandiculars.size() ; iperpand++ ) {
      TrackElement*  perpandicular = perpandiculars[iperpand];
      DataNegociate* data          = perpandicular->getDataNegociate();

      if ( perpandicular->isFixed() ) continue;
      if ( not data ) continue;
      if ( not perpandicular->getTrack() ) continue;
      if ( not Manipulator(perpandicular,_fsm).canRipup()
         or (data->getState() >= DataNegociate::MaximumSlack) ) continue;

      if ( moveLeft ) {
        if ( perpandicular->getTargetAxis() == _event->getAxisHistory() )
          _fsm.addAction ( perpandicular, SegmentAction::OtherRipupPerpandAndPacking );
      } else {
        if ( perpandicular->getSourceAxis() == _event->getAxisHistory() )
          _fsm.addAction ( perpandicular, SegmentAction::OtherRipupPerpandAndPacking );
      }
    }
  }


  void  Manipulator::repackPerpandiculars ( uint32_t flags )
  {
    cdebug_log(159,1) << "Manipulator::repackPerpandiculars()" << endl;

    uint32_t  parallelActionFlags      = SegmentAction::SelfRipup|SegmentAction::EventLevel4;
    uint32_t  perpandicularActionFlags = SegmentAction::SelfRipupPerpand;
    
    if (flags & Manipulator::PerpandicularsFirst) {
      parallelActionFlags      &= ~SegmentAction::EventLevel4;
      perpandicularActionFlags |=  SegmentAction::EventLevel4;
    }

    const vector<TrackElement*>& perpandiculars = _event->getPerpandiculars();
    for ( size_t iperpand=0 ; iperpand<perpandiculars.size() ; iperpand++ ) {
      TrackElement*  perpandicular = perpandiculars[iperpand];
      DataNegociate* data          = perpandicular->getDataNegociate();

      if (perpandicular->isFixed ()) continue;
    //if (perpandicular->isGlobal()) continue;
      if (not data) continue;
      if (data->getState() >= DataNegociate::RepairFailed) continue;

      if (RoutingEvent::getStage() == Anabatic::StageRepair) {
        if (_segment->getDataNegociate()->getState() < DataNegociate::Repair)
          _segment->getDataNegociate()->resetRipupCount();

        data->setState( DataNegociate::Repair, Flags::ResetCount );
      }

      cdebug_log(159,0) << "Perpandicular ripup: " << perpandicular << endl;
      _fsm.addAction( perpandicular, perpandicularActionFlags );
    }
    _fsm.addAction( _segment, parallelActionFlags );

    cdebug_tabw(159,-1);
  }


  void  Manipulator::avoidStackedVias ( DbU::Unit axis )
  {
    cdebug_log(159,1) << "Manipulator::avoidStackedVias()" << endl;

    uint32_t  perpandicularActionFlags = SegmentAction::SelfRipupPerpand;

    const vector<TrackElement*>& perpandiculars = _event->getPerpandiculars();
    for ( size_t iperpand=0 ; iperpand<perpandiculars.size() ; iperpand++ ) {
      TrackElement*  perpandicular = perpandiculars[iperpand];
      DataNegociate* data          = perpandicular->getDataNegociate();

      if (perpandicular->isFixed ()) continue;
      if (not data) continue;
      if (data->getState() >= DataNegociate::RepairFailed) continue;
      if (not perpandicular->getTrack()) continue;
      if (perpandicular->getDepth() <= _segment->getDepth()) continue;

      cdebug_log(159,0) << "P: " << perpandicular << endl;
      if (perpandicular->getSourceAxis() == _segment->getAxis()) {
        if (not perpandicular->getTrack()->hasViaMarker(perpandicular->getNet(),Interval(axis)))
          continue;
      } else if (perpandicular->getTargetAxis() == _segment->getAxis()) { 
        if (not perpandicular->getTrack()->hasViaMarker(perpandicular->getNet(),Interval(axis)))
          continue;
      } else
        continue;

      if (RoutingEvent::getStage() == Anabatic::StageRepair) {
        if (_segment->getDataNegociate()->getState() < DataNegociate::Repair)
          _segment->getDataNegociate()->resetRipupCount();

        data->setState( DataNegociate::Repair, Flags::ResetCount );
      }

      cdebug_log(159,0) << "Stacked VIA ripup: " << perpandicular << endl;
      _fsm.addAction( perpandicular, perpandicularActionFlags );
    }

    cdebug_tabw(159,-1);
  }


  bool  Manipulator::avoidBlockage ()
  {
    cdebug_log(159,1) << "Manipulator::avoidBlockage()" << endl;

    if (not _segment->isVertical()) {
      cdebug_tabw(159,-1);
      return false;
    }

    RoutingPlane* plane    = Session::getKatanaEngine()->getRoutingPlaneByLayer(_segment->getLayer());
    AutoContact*  terminal = _segment->base()->getAutoSource();
    AutoContact*  turn     = _segment->base()->getAutoTarget();

    if (not terminal->isTerminal()) std::swap( terminal, turn );

    TrackElement*  perpandicular = _event->getPerpandiculars()[0];
    DataNegociate* data          = perpandicular->getDataNegociate();

    if (not data or (data->getState() >= DataNegociate::RepairFailed)) {
      cdebug_tabw(159,-1);
      return false;
    }

    if (_segment->isNonPref()) {
      if (_segment->canPromoteToPref(Flags::NoFlags)) {
        _segment->promoteToPref();
      } else {
        cdebug_tabw(159,-1);
        return false;
      }
    } else {
      _fsm.addAction ( _segment     , SegmentAction::SelfRipup|SegmentAction::EventLevel1 );
      _fsm.addAction ( perpandicular, SegmentAction::Perpandicular
                                    | SegmentAction::Ripup
                                    | SegmentAction::EventLevel4 );
    }
      
    cdebug_tabw(159,-1);
    return true;

    // Interval xspan ( terminal->getX() );
    // xspan.inflate( ( plane->getLayerGauge()->getPWireWidth()
    //                + plane->getLayerGauge()->getPitch()
    //                - plane->getLayerGauge()->getWireWidth()) / 2 );

    // Box termConstraints ( terminal->getConstraintBox() );
    // Box turnConstraints ( turn    ->getConstraintBox() );
    // Interval axisRange = terminal->getUConstraints( Flags::Vertical );
    // axisRange.inflate( plane->getLayerGauge()->getPitch() );
    // cdebug_log(159,0) << "Axis range (UConstraints) " << axisRange << endl;

    // size_t offset      = Track::npos;
    // size_t minBlockage = Track::npos;
    // size_t maxBlockage = Track::npos;
    // for ( Track* track : Tracks_Range::get(plane,axisRange) ) {
    //   if (offset == Track::npos) offset = track->getIndex();
    //   cdebug_log(159,0) << "| track=" << track << endl;
    //   Interval  freeInterval = track->getFreeInterval( xspan.getCenter(), _segment->getNet() );
    //   if (freeInterval.contains(xspan)) continue;

    //   size_t begin = Track::npos;
    //   size_t end   = Track::npos;
    //   track->getOverlapBounds( xspan, begin, end );
    //   if (begin == Track::npos) continue;

    //   for ( bool trackDone=false ; not trackDone and (begin < end) ; begin++ ) {
    //     TrackElement* element = track->getSegment( begin );
    //     if (element->getNet() == _segment->getNet()) continue;
    //     if (xspan.getIntersection( element->getCanonicalInterval() ).getSize() == 0) continue;
    //     if (element->isBlockage() or element->isFixed()) {
    //       trackDone = true;
    //       if (track->getIndex() == offset) {
    //         minBlockage = track->getIndex();
    //         continue;
    //       }
    //       if ((minBlockage != Track::npos) and (minBlockage+1 == track->getIndex())) {
    //         minBlockage = track->getIndex();
    //         continue;
    //       }
    //       maxBlockage = track->getIndex();
    //     }
    //   }
    //   if (maxBlockage != Track::npos) break;
    // }
    // cdebug_log(159,0) << "minBlockage=" << minBlockage << endl;
    // cdebug_log(159,0) << "maxBlockage=" << maxBlockage << endl;
    // Interval nonBlocked ( (minBlockage == Track::npos) ? terminal->getGCell()->getYMin()
    //                                                    : plane->getTrackByIndex(minBlockage)->getAxis()
    //                     , (maxBlockage == Track::npos) ? terminal->getGCell()->getYMax()
    //                                                    : plane->getTrackByIndex(maxBlockage)->getAxis() );
    // cdebug_log(159,0) << "Non blocked vertical " << nonBlocked << endl;
    // Interval turnVConstraints = Interval( turn    ->getUConstraints(Flags::Vertical) );
    // Interval termVConstraints = Interval( terminal->getUConstraints(Flags::Vertical) );
    // turnVConstraints.inflate( perpandicular->getPitch() );
    // turnVConstraints.intersection( nonBlocked );
    // termVConstraints.intersection( nonBlocked );

    // cdebug_log(159,0) << "Using: pitch=" << DbU::getValueString(perpandicular->getPitch())
    //                   << " axis=" << DbU::getValueString(perpandicular->getAxis())
    //                   << " pp=" << perpandicular << endl;
    // terminal->setConstraintBox( Box( termConstraints.getXMin()
    //                                , termVConstraints.getVMin()
    //                                , termConstraints.getXMax()
    //                                , termVConstraints.getVMax()
    //                                ) );
    // turn->setConstraintBox( Box( turnConstraints.getXMin()
    //                            , turnVConstraints.getVMin()
    //                            , turnConstraints.getXMax()
    //                            , turnVConstraints.getVMax()
    //                            ) );

    // cdebug_log(159,0) << "Restrict: " << terminal << " to " << terminal->getConstraintBox() << endl;
    // cdebug_log(159,0) << "Restrict: " << turn     << " to " << turn    ->getConstraintBox() << endl;

    // _fsm.addAction ( perpandicular, SegmentAction::SelfRipupPerpand|SegmentAction::EventLevel4 );

    // cdebug_tabw(159,-1);
    // return true;
  }


}  // Katana namespace.
