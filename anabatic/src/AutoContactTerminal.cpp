// -*- C++ -*-
//
// This file is part of the Coriolis Software.
// Copyright (c) UPMC 2012-2018, All Rights Reserved
//
// +-----------------------------------------------------------------+
// |                   C O R I O L I S                               |
// |         A n a b a t i c  -  Routing Toolbox                     |
// |                                                                 |
// |  Author      :                    Jean-Paul CHAPUT              |
// |  E-mail      :            Jean-Paul.Chaput@lip6.fr              |
// | =============================================================== |
// |  C++ Module  :       "./AutoContactTerminal.cpp"                |
// +-----------------------------------------------------------------+


#include <cstdlib>
#include <climits>
#include <sstream>
#include "hurricane/Bug.h"
#include "hurricane/Error.h"
#include "hurricane/Warning.h"
#include "hurricane/Layer.h"
#include "hurricane/ViaLayer.h"
#include "hurricane/BasicLayer.h"
#include "hurricane/Technology.h"
#include "hurricane/Net.h"
#include "hurricane/Plug.h"
#include "hurricane/RoutingPad.h"
#include "hurricane/Vertical.h"
#include "hurricane/Horizontal.h"
#include "hurricane/Pin.h"
#include "hurricane/DebugSession.h"
#include "crlcore/RoutingGauge.h"
#include "anabatic/AutoContactTerminal.h"
#include "anabatic/AutoContactTurn.h"
#include "anabatic/AutoVertical.h"
#include "anabatic/AutoHorizontal.h"
#include "anabatic/Session.h"


namespace Anabatic {

  using std::ostringstream;
  using Hurricane::Bug;
  using Hurricane::Error;
  using Hurricane::DebugSession;
  using Hurricane::Transformation;
  using Hurricane::Entity;
  using Hurricane::Occurrence;
  using Hurricane::Pin;


// -------------------------------------------------------------------
// Class  :  "Anabatic::AutoContactTerminal".


  AutoContactTerminal* AutoContactTerminal::create ( GCell*       gcell
                                                   , Component*   anchor
                                                   , const Layer* layer
                                                   , Point        point
                                                   , DbU::Unit    width
                                                   , DbU::Unit    height
                                                   )
  {
    cdebug_log(145,1) << "AutoContactTerminal::create(... Point, ...) " << endl;
    cdebug_log(145,0)   << "@" << point << endl; 

    anchor->getBodyHook()->detach();

    AutoContactTerminal* autoContact = AutoContactTerminal::create( gcell
                                                                  , anchor
                                                                  , layer
                                                                  , point.getX(), point.getY()
                                                                  , width, height
                                                                  );
    cdebug_tabw(145,-1);
    return autoContact;
  }


  AutoContactTerminal* AutoContactTerminal::create (       GCell*     gcell
                                                   ,       Component* anchor
                                                   , const Layer*     layer
                                                   , const DbU::Unit  x
                                                   , const DbU::Unit  y
                                                   , const DbU::Unit  width
                                                   , const DbU::Unit  height
                                                   )
  {
    cdebug_log(145,0) << "AutoContactTerminal::create(... x, y, ...) " << endl;
    cdebug_log(145,0) << "@ x:" << DbU::getValueString(x) << " y:" << DbU::getValueString(y) << endl; 

    _preCreate( gcell, anchor->getNet(), layer );

    Point anchorPosition = anchor->getPosition();

    Contact* contact = Contact::create( anchor
                                      , layer
                                      , x - anchorPosition.getX()
                                      , y - anchorPosition.getY()
                                      , width
                                      , height
                                      );
    AutoContactTerminal* autoContact = new AutoContactTerminal( gcell, contact );
    
    autoContact->_postCreate();
    autoContact->unsetFlags( CntInCreationStage );

    cdebug_log(145,0) << "create(Component*) " << autoContact << endl;
    return autoContact;
  }


  AutoContactTerminal::AutoContactTerminal ( GCell* gcell, Contact* contact )
    : AutoContact(gcell,contact)
    , _segment   (NULL)
  {
    setFlags( CntTerminal );
  }


  AutoContactTerminal::~AutoContactTerminal ()
  { }


  bool  AutoContactTerminal::isEndPoint () const
  {
    RoutingPad* rp = dynamic_cast<RoutingPad*>( getAnchor() );
    return (rp->getBodyHook()->getSlaveHooks().getSize() == 1);
  }


  bool  AutoContactTerminal::isOnPin () const
  {
    RoutingPad* rp = dynamic_cast<RoutingPad*>( getAnchor() );
    return (dynamic_cast<Pin*>(rp->getOccurrence().getEntity()) != NULL);
  }


  AutoSegment* AutoContactTerminal::getOpposite ( const AutoSegment* ) const
  { return NULL; }


  AutoSegment* AutoContactTerminal::getPerpandicular ( const AutoSegment* ) const
  { return NULL; }


  AutoSegment* AutoContactTerminal::getSegment ( unsigned int index ) const
  {
    if (_segment) {
      switch ( index ) {
        case 0: return (_segment->isHorizontal()) ? _segment : NULL;
        case 2: return (_segment->isVertical  ()) ? _segment : NULL;
      }
    }
    return NULL;
  }


  RoutingPad* AutoContactTerminal::getRoutingPad () const
  { return dynamic_cast<RoutingPad*>(getAnchor()); }


  AutoSegments  AutoContactTerminal::getRpConnecteds () const
  { return AutoSegments_OnRoutingPad(this); }


  Box  AutoContactTerminal::getNativeConstraintBox () const
  {
    cdebug_log(145,1) << "AutoContactTerminal::getNativeConstraintBox()" << endl;

    if (isUserNativeConstraints()) {
      cdebug_log(145,1) << "  Native constraints sets by user:" << getConstraintBox() << endl;
      cdebug_tabw(145,-1);
      cdebug_tabw(145,-1);
      return getConstraintBox();
    }

    Component* component = getAnchor();
    if (component == NULL) {
      cerr << Error( "%s is not anchored.", getString(this).c_str() ) << endl;
      cdebug_tabw(145,-1);
      return _gcell->getBoundingBox();
    }

    RoutingLayerGauge* lg       = Session::getLayerGauge( Session::getLayerDepth(component->getLayer()) );
    DbU::Unit          xborder  = 0;
    DbU::Unit          yborder  = 0;

    if (getLayer()->getCut()) {
      const Layer* viaLayer = Session::getContactLayer( lg->getDepth() );
      if (viaLayer) {
        if (lg->isHorizontal() and (lg->getDepth() != 0)) {
          xborder = Session::getViaWidth( lg->getDepth() )/2
                  + viaLayer->getBottomEnclosure( Layer::EnclosureH );
        } else {
          yborder = Session::getViaWidth( lg->getDepth() )/2
                  + viaLayer->getBottomEnclosure( Layer::EnclosureV );
          xborder = Session::getViaWidth( lg->getDepth() )/2
                  + viaLayer->getBottomEnclosure( Layer::EnclosureH );
        }
      }
      
      if (Session::getRoutingGauge()->isSymbolic()) {
      // SxLib bug: METAL1 terminal segments are 0.5 lambdas too shorts on
      // their extremities. Should modificate all the standard cells layout...
      // HARDCODED.
        if (getString(Session::getRoutingGauge()->getName()).substr(0,6) == "msxlib")
          yborder -= DbU::fromLambda( 1.0 );
        else
          yborder -= DbU::fromLambda( (lg->getDepth() == 0) ? 0.5 : 0.0 );
      }
    } else {
      xborder = yborder = lg->getWireWidth() / 2;
    }

    DbU::Unit   xMin;
    DbU::Unit   xMax;
    DbU::Unit   yMin;
    DbU::Unit   yMax;
    Pin*        pin        = nullptr;
    Vertical*   vertical   = nullptr;
    Horizontal* horizontal = nullptr;
    RoutingPad* routingPad = nullptr;

    if ( (horizontal = dynamic_cast<Horizontal*>(component)) ) {
      cdebug_log(145,0) << "Anchor: " << horizontal << "@" << horizontal->getSourcePosition() << endl;
      xMin = horizontal->getSourcePosition().getX();
      xMax = horizontal->getTargetPosition().getX();
      yMin = yMax
           = horizontal->getTargetPosition().getY();
    } else if ( (vertical = dynamic_cast<Vertical*>(component)) ) {
      cdebug_log(145,0) << "Anchor: " << vertical << "@" << vertical->getSourcePosition() << endl;
      yMin = vertical->getSourcePosition().getY();
      yMax = vertical->getTargetPosition().getY();
      xMin = xMax
           = vertical->getTargetPosition().getX();
    } else if ( (routingPad = dynamic_cast<RoutingPad*>(component)) ) {
      Occurrence     occurrence     = routingPad->getOccurrence();
      Transformation transformation = occurrence.getPath().getTransformation();

      horizontal = dynamic_cast<Horizontal*>( occurrence.getEntity() );
      vertical   = dynamic_cast<Vertical*  >( occurrence.getEntity() );
      pin        = dynamic_cast<Pin*       >( occurrence.getEntity() );

      cdebug_log(145,0) << "Anchor: " << occurrence.getEntity() << endl;
      cdebug_log(145,0) << "transf: " << transformation << endl;

      if (horizontal or vertical or pin) {
        Box bb;
      // Assume that transformation contains no rotations (for now).
        if (horizontal) { bb = horizontal->getBoundingBox(); const_cast<AutoContactTerminal*>(this)->setFlags( CntOnHorizontal ); }
        if (vertical)   { bb = vertical  ->getBoundingBox(); const_cast<AutoContactTerminal*>(this)->setFlags( CntOnVertical ); }
        if (pin)        { bb = pin       ->getBoundingBox(); const_cast<AutoContactTerminal*>(this)->setFlags( CntOnPin ); }

        if (Session::getRoutingGauge()->isSymbolic() and (lg->getDepth() == 0)) {
          if (vertical and (vertical->getWidth() == DbU::fromLambda(1.0))) {
            cerr << Error( "AutoContactTerminal::getNativeConstraintBox(): Anchored on narrow METAL1 vertical.\n"
                         "        On: %s"
                         , getString(this).c_str()
                         ) << endl;
            bb.inflate( DbU::fromLambda(0.5), 0 );
          }
        }
        
        transformation.applyOn( bb );
        cdebug_log(145,0) << "BB:" << bb << endl;
        cdebug_log(145,0) << "Shrink border x:" << DbU::getValueString(xborder)
                          <<              " y:" << DbU::getValueString(yborder)
                          << endl;

        if (Session::getRoutingGauge()->isSymbolic()) {
          if (lg->isHorizontal() xor (horizontal != nullptr)) {
            cdebug_log(145,0) << "Gauge and segment orientation differ, rotating VIA bottom." << endl;
            std::swap( xborder, yborder );
          }
        } else {
          if ((bb.getHeight() > 2*xborder) and (bb.getWidth () > 2*yborder)) {
            if (lg->isVertical()) {
              if (xborder < yborder) {
                cdebug_log(145,0) << "H gauge and (xborder < yborder) -> rotate VIA bot metal." << endl;
                std::swap( xborder, yborder );
                base()->setRotatedBottomMetal( true );
              }
            } else {
              if (xborder > yborder) {
                cdebug_log(145,0) << "V gauge and (xborder > yborder) -> rotate VIA bot metal." << endl;
                std::swap( xborder, yborder );
                base()->setRotatedBottomMetal( true );
              }
            }
          }
        }

        bb.inflate( -xborder, -yborder );
        xMin = bb.getXMin();
        yMin = bb.getYMin();
        xMax = bb.getXMax();
        yMax = bb.getYMax();
        if (bb.isEmpty()) {
          cerr << Error( "AutoContactTerminal::getNativeConstraintBox(): Empty native constraints.\n"
                         "        On: %s"
                       , getString(this).c_str()
                       ) << endl;
        }
      } else {
        xMin = xMax = component->getPosition().getX();
        yMin = yMax = component->getPosition().getY();
      }

#if FOR_SYMBOLIC_LAYERS
      Entity*         entity = routingPad->getOccurrence().getEntity();
      Transformation  transf = routingPad->getOccurrence().getPath().getTransformation();
      cdebug_log(145,0) << "Anchor: " << routingPad << endl;

      int rpOrient = 1;
      switch ( transf.getOrientation() ) {
        case Transformation::Orientation::R1:
        case Transformation::Orientation::R3:
        case Transformation::Orientation::XR:
        case Transformation::Orientation::YR:
          rpOrient = 2;
          break;
        default:
          break;
      }

      if (dynamic_cast<Horizontal*>(entity)) {
      // rpOrient *is* the rotation.
      } else if ( dynamic_cast<Vertical*>(entity) ) {
      // rpOrient is the inverse rotation.
        rpOrient = (rpOrient == 1) ? 2 : 1;
      } else {
        rpOrient = 0;
      }
      
      switch ( rpOrient ) {
        case 1:
          xMin = routingPad->getSourcePosition().getX();
          xMax = routingPad->getTargetPosition().getX();
          yMin = yMax
               = routingPad->getTargetPosition().getY();
          break;
        case 2:
          yMin = routingPad->getSourcePosition().getY();
          yMax = routingPad->getTargetPosition().getY();
          xMin = xMax
               = routingPad->getTargetPosition().getX();
          break;
        default:
          xMin = xMax = routingPad->getPosition().getX();
          yMin = yMax = routingPad->getPosition().getY();
          break;
      }
#endif
    } else {
      xMin = xMax = component->getPosition().getX();
      yMin = yMax = component->getPosition().getY();
    }

    order( xMin, xMax );
    order( yMin, yMax );
    Box bb ( xMin, yMin, xMax, yMax );

    if (_segment and _segment->isWide()) {
      if (dynamic_cast<AutoHorizontal*>(_segment)) bb.inflate( 0, 0, 0, -_segment->getWidth() );
      else                                         bb.inflate( 0, 0, -_segment->getWidth(), 0 );
    }

    cdebug_log(145,0) << "| Using (y): "
                      << DbU::getValueString(bb.getYMin()) << " "
                      << DbU::getValueString(bb.getYMax()) << " " << bb << endl;

    cdebug_tabw(145,-1);
    return bb;
  }


  void  AutoContactTerminal::_invalidate ( Flags flags )
  {
    cdebug_log(145,0) << "flags:" << flags.asString(FlagsFunction) << endl;
    if (_segment) _segment->invalidate( flags|Flags::Propagate );
  }


  void  AutoContactTerminal::cacheDetach ( AutoSegment* segment )
  {
    if (_segment == segment) {
      cdebug_log(145,0) << _getTypeName() << "::cacheDetach() " << this << endl;
    //_segment->unsetFlags( AutoSegment::SegAxisSet );
      _segment = NULL;
      setFlags( CntInvalidatedCache );
      unsetFlags( CntDrag );
    }
  }


  void  AutoContactTerminal::cacheAttach ( AutoSegment* segment )
  {
    DebugSession::open( getNet(), 145, 150 );

    cdebug_log(145,1) << _getTypeName() << "::cacheAttach() " << this << endl;

    if (_segment) {
      cerr << Bug( "%s::cacheAttach() On %s,\n"
                   "      cache has not been cleared first, cancelled."
                 , _getTypeName().c_str(), getString(this).c_str()
                 ) << endl;
      cdebug_tabw(145,-1);
      DebugSession::close();
      return;
    }
    _segment = segment;
    unsetFlags( CntInvalidatedCache  );

    Box landingZone = getNativeConstraintBox();
    if (  (dynamic_cast<AutoHorizontal*>(_segment) and (landingZone.getWidth () > 0))
       or (dynamic_cast<AutoVertical*>  (_segment) and (landingZone.getHeight() > 0)) ) {
      _segment->setFlags( AutoSegment::SegDrag|AutoSegment::SegAxisSet );
      if (getRoutingPad()->getLayer() == _segment->getLayer())
        _segment->setFlags( AutoSegment::SegDragSameLayer );
      setFlags( CntDrag );

      cdebug_log(145,0) << "Drag Contact/Segment set" << endl;
      cdebug_log(145,0) << "  " << this << endl;
    }

    cdebug_log(145,0) << "Cached:" << _segment << endl;
    cdebug_tabw(145,-1);
    DebugSession::close();
  }


  void  AutoContactTerminal::updateCache ()
  {
    DebugSession::open( getNet(), 145, 150 );

    cdebug_log(145,1) << _getTypeName() << "::updateCache() " << this << endl;

    Component*   anchor;
    Horizontal** horizontals = new Horizontal* [2];
    Vertical**   verticals   = new Vertical*   [2];

    _getTopology( base(), anchor, horizontals, verticals, 2 );

    if (anchor == NULL)
      showTopologyError( "Terminal is missing an anchor (RoutingPad or Component)." );

    size_t count = 0;
    if (horizontals[0] != NULL) ++count;
    if (horizontals[1] != NULL) ++count;
    if (verticals  [0] != NULL) ++count;
    if (verticals  [1] != NULL) ++count;
    if (count != 1) {
      showTopologyError( "Terminal has not *exactly* one segment." );
    }
    if (horizontals[0] != NULL ) {
      _segment = Session::lookup( horizontals[0] );
      if (getFlags() & (CntOnHorizontal|CntOnPin)) {
        setFlags( CntDrag );
        _segment->setFlags( AutoSegment::SegDrag|AutoSegment::SegFixedAxis );
        if (getRoutingPad()->getLayer() == _segment->getLayer())
          _segment->setFlags( AutoSegment::SegDragSameLayer );
      }
    } else {
      _segment = Session::lookup( verticals[0] );
      if (getFlags() & (CntOnVertical|CntOnPin)) {
        setFlags( CntDrag );
        _segment->setFlags( AutoSegment::SegDrag|AutoSegment::SegFixedAxis );
        if (getRoutingPad()->getLayer() == _segment->getLayer())
          _segment->setFlags( AutoSegment::SegDragSameLayer );
      }
    }
    if (_segment == NULL) {
      ostringstream os;
      os << this << ", AutoSegment lookup failed for:"
         << "\n        h1: " << horizontals[0] 
         << "\n        v1: " << verticals[0];

      delete [] horizontals;
      delete [] verticals;

      showTopologyError( os.str() );
      throw Error( os.str() );
    }
    unsetFlags( CntInvalidatedCache );
    cdebug_log(145,0) << "seg:" << _segment << endl;

    delete [] horizontals;
    delete [] verticals;

    cdebug_tabw(145,-1);
    DebugSession::close();
  }


  void  AutoContactTerminal::updateGeometry ()
  {
    DebugSession::open( getNet(), 145, 150 );

    cdebug_log(145,1) << _getTypeName() << "::updateGeometry() " << this << endl;

    if (isInvalidatedCache()) updateCache();
    if (isInvalidatedCache()) {
      cerr << Error( "%s::updateGeometry() %s: Unable to restore cache."
                   , _getTypeName().c_str(), getString(this).c_str() ) << endl;
      cdebug_tabw(145,-1);
      return;
    }

    base()->invalidate( false );
    unsetFlags( CntInvalidated );

    ostringstream message;
    if (not hasBadTopology()) {
      if (getAnchor()->getLayer() == getLayer()) setFlags  ( CntMetalOnly );
      else                                       unsetFlags( CntMetalOnly );
      Box anchorBb = getAnchor()->getBoundingBox();
      anchorBb.inflate( Session::getViaWidth (getAnchor()->getLayer())
                      - Session::getWireWidth(getAnchor()->getLayer()) );

      if (_segment->isHorizontal()) {
        DbU::Unit axis = _segment->getY();
        if (_segment->isWide()) {
          axis += (- _segment->getWidth() + Session::getWireWidth(_segment->getLayer())) / 2;
          setHeight( _segment->getContactWidth() );
        }

        if (canDrag()) {
          AutoContact* opposite      = _segment->getOppositeAnchor(this);
          AutoSegment* perpandicular = opposite->getPerpandicular( _segment );
          if (perpandicular) {
            cdebug_log(145,0) << "Draging H interval ["
                              << DbU::getValueString(getCBXMin()) << " "
                              << DbU::getValueString(getCBXMax()) << "]" << endl;
            // Point onGrid = Session::getNearestGridPoint( Point(perpandicular->getAxis(),getY())
            //                                            , getConstraintBox() );
            // DbU::Unit x = onGrid.getX();
            DbU::Unit x = perpandicular->getAxis();
            x = std::min( x, getCBXMax() );
            x = std::max( x, getCBXMin() );
            setX( x );
            cdebug_log(145,0) << "Dragging to X @" << DbU::getValueString(x)
            //<< " pitched:" << DbU::getValueString(onGrid.getX())
                              << " " << getConstraintBox() << endl;
          }
        }

        if (not getUConstraints(Flags::Vertical).contains(axis)) {
          cdebug_log(145,0) << "Cached: " << _segment << endl;
          message << "Terminal horizontal segment Y " << DbU::getValueString(axis)
                  << " axis is outside RoutingPad " << getUConstraints(Flags::Vertical) << ".";

          Interval intv;
          _segment->getConstraints( intv );
          message << "\n        Segment constraints: " << intv << endl;

          Flags flags = Flags::NoFlags;
          if (_segment->isCreated()) flags |= Flags::CParanoid;
          showTopologyError( message.str(), flags );
        } else
          setY( _segment->getY() );
      } else {
        DbU::Unit axis = _segment->getX();
        if (_segment->isWide()) {
          axis += (- _segment->getWidth() + Session::getWireWidth(_segment->getLayer())) / 2;
          setWidth ( _segment->getContactWidth() );
          setHeight( anchorBb.getHeight() );

          cdebug_log(145,0) << "Contact for wide segment." << endl;
        }

        if (canDrag()) {
          AutoContact* opposite      = _segment->getOppositeAnchor(this);
          AutoSegment* perpandicular = opposite->getPerpandicular( _segment );
          if (perpandicular) {
            cdebug_log(145,0) << "Dragging V interval ["
                              << DbU::getValueString(getCBYMin()) << " "
                              << DbU::getValueString(getCBYMax()) << "]" << endl;
            DbU::Unit y = perpandicular->getAxis();
            y = std::min( y, getCBYMax() );
            y = std::max( y, getCBYMin() );
            Point onGrid = Session::getNearestGridPoint( Point(getX(),y), getConstraintBox() );
            setY( onGrid.getY() );
            cdebug_log(145,0) << "Draging to Y @" << DbU::getValueString(y)
                              << " pitched:" << DbU::getValueString(onGrid.getY())
                              << " " << getConstraintBox() << endl;
          }
        }

        if (not getUConstraints(Flags::Horizontal).contains(axis)) {
          cdebug_log(145,0) << "Cached: " << _segment << endl;
          message << "Terminal vertical segment X " << DbU::getValueString(axis)
                  << " axis is outside RoutingPad " << getUConstraints(Flags::Horizontal) << ".";

          Flags flags = Flags::NoFlags;
          if (_segment->isCreated()) flags |= Flags::CParanoid;
          showTopologyError( message.str(), flags );
        } else
          setX( _segment->getX() );
      }
    }

    cdebug_tabw(145,-1);
    DebugSession::close();
  }


  void  AutoContactTerminal::updateTopology ()
  {
    DebugSession::open( getNet(), 145, 150 );

    cdebug_log(145,1) << _getTypeName() << "::updateTopology() " << this << endl;

    if (isInvalidatedCache()) updateCache();
    if (isInvalidatedCache()) {
      cerr << Error( "%s::updateGeometry() %s: Unable to restore cache."
                   , _getTypeName().c_str(), getString(this).c_str() ) << endl;
      cdebug_tabw(145,-1);
      return;
    }

    RoutingGauge* rg           = Session::getRoutingGauge();
    size_t        anchorDepth  = rg->getLayerDepth( (_flags & CntIgnoreAnchor) ? getLayer()
                                                                               : getAnchor()->getLayer() );
    size_t        segmentDepth = rg->getLayerDepth( _segment->getLayer() );
    size_t        delta        = abssub( anchorDepth, segmentDepth );

    if (delta > 3) {
      showTopologyError( "Sheared Terminal, layer delta exceed 3." );
      setFlags( CntBadTopology );
    } else {
      if (delta > 1) {
        AutoSegment* parallel = nullptr;
        _segment->makeDogleg( this, parallel );
        delta = abssub( anchorDepth, rg->getLayerDepth( _segment->getLayer() ) );
        cdebug_log(145,0) << "Delta: " << delta << " Update seg: " << _segment << endl;
      }
      if (delta == 0) setLayerAndWidth( delta, anchorDepth );
      if (delta == 1) setLayerAndWidth( delta, std::min(anchorDepth,segmentDepth) );
    }
    _segment->invalidate( this );

    unsetFlags( CntInvalidatedTopology );
    cdebug_tabw(145,-1);
    DebugSession::close();
  }


  void  AutoContactTerminal::forceOnGrid ( Point gridPoint )
  {
    setFlags( CntUserNativeConstraints );
    setConstraintBox( Box(gridPoint) );
  }


  string  AutoContactTerminal::_getTypeName () const
  { return "ContactTerminal"; }


} // Anabatic namespace.
