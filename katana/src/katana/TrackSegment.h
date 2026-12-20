// -*- C++ -*-
//
// This file is part of the Coriolis Software.
// Copyright (c) Sorbonne Université 2008-2022, All Rights Reserved
//
// +-----------------------------------------------------------------+
// |                   C O R I O L I S                               |
// |      K i t e  -  D e t a i l e d   R o u t e r                  |
// |                                                                 |
// |  Author      :                    Jean-Paul CHAPUT              |
// |  E-mail      :       Jean-Paul.Chaput@asim.lip6.fr              |
// | =============================================================== |
// |  C++ Header  :  "./katana/TrackSegment.h"                       |
// +-----------------------------------------------------------------+


#pragma  once
#include <set>
#include <functional>
#include "katana/TrackElement.h"


namespace Katana {

  using std::string;
  using std::map;
  using std::set;
  using Hurricane::Record;
  using Hurricane::Interval;
  using Hurricane::DbU;
  using Hurricane::Net;
  using Hurricane::Layer;
  using Anabatic::AutoSegment;

  class DataNegociate;
  class Track;
  class TrackCost;
  class GCellsSegments;


// -------------------------------------------------------------------
// Class  :  "TrackSegment".

  enum TrackSegmentFlag { NoFlags        = 0
                        , PriorityLocked = (1 << 0)
                        };

  class TrackSegment : public TrackElement {
    public:
      class CompareById {
        public:
          inline bool  operator() ( const TrackSegment* lhs, const TrackSegment* rhs ) const;
      };

    public:
      static  TrackElement*         create                 ( AutoSegment*, Track*, bool& created );
      static  size_t                getAllocateds          ();
    public:                                                
    // Wrapped AutoSegment Functions (when applicable).
      virtual AutoSegment*          base                   () const;
      virtual Segment*              getSegment             () const;
      virtual bool                  isFixed                () const;
      virtual bool                  isFixedAxis            () const;
      virtual bool                  isHorizontal           () const;
      virtual bool                  isVertical             () const;
      virtual bool                  isLocal                () const;
      virtual bool                  isGlobal               () const;
      virtual bool                  isWeakGlobal           () const;
      virtual bool                  isBipoint              () const;
      virtual bool                  isTerminal             () const;
      virtual bool                  isDrag                 () const;
      virtual bool                  isStrongTerminal       ( Flags flags=Flags::NoFlags ) const;
      virtual bool                  isStrap                () const;
      virtual bool                  isUnbreakable          () const;
      virtual bool                  isForOffgrid           () const;
      virtual bool                  isSlackened            () const;
      virtual bool                  isDogleg               () const;
      virtual bool                  isShortDogleg          () const;
      virtual bool                  isReduced              () const;
      virtual bool                  isUTurn                () const;
      virtual bool                  isUserDefined          () const;
      virtual bool                  isAnalog               () const;
      virtual bool                  isWide                 () const;
      virtual bool                  isShortNet             () const;
      virtual bool                  isShortTerminal        () const;
      virtual bool                  isNonPrefOnVSmall      () const;
      virtual bool                  isPriorityLocked       () const;
    // Predicates.
      virtual bool                  hasSymmetric           () const;
      virtual bool                  canDogleg              ();
      virtual bool                  canDogleg              ( Interval );
      virtual bool                  canDogleg              ( Anabatic::GCell*, GCellsSegments&, Flags flags=0 );
      virtual bool                  canPivotUp             ( float reserve, Flags ) const;
      virtual bool                  canPivotDown           ( float reserve, Flags ) const;
      virtual bool                  canMoveUp              ( float reserve, Flags ) const;
      virtual bool                  canSlacken             () const;
      virtual bool                  canRealign             () const;
      virtual bool                  canReduce              () const;
      virtual float                 getMaxUnderDensity     ( Flags ) const;
      virtual unsigned long         getId                  () const;
      virtual Flags                 getDirection           () const;
      virtual Net*                  getNet                 () const;
      virtual DbU::Unit             getWidth               () const;
      virtual const Layer*          getLayer               () const;
      virtual unsigned int          getDepth               () const;
      virtual DbU::Unit             getPitch               () const;
      virtual DbU::Unit             getPPitch              () const;
      virtual DbU::Unit             getExtensionCap        ( Flags ) const;
      virtual unsigned long         getFreedomDegree       () const;
      virtual float                 getPriority            () const;
      virtual uint32_t              getBreakLevel          () const;
      virtual TrackElement*         getNext                () const;
      virtual TrackElement*         getPrevious            () const;
      virtual TrackElement*         getParent              () const;
      virtual DbU::Unit             getAxis                () const;
      virtual DbU::Unit             getSourceAxis          () const;
      virtual DbU::Unit             getTargetAxis          () const;
      virtual Interval              getFreeInterval        () const;
      virtual Interval              getSourceConstraints   () const;
      virtual Interval              getTargetConstraints   () const;
      virtual DataNegociate*        getDataNegociate       ( Flags flags=Flags::DataSelf ) const;
    //virtual size_t                getGCells              ( GCellSegs& ) const;
      virtual TrackElement*         getSourceDogleg        ();
      virtual TrackElement*         getTargetDogleg        ();
      virtual TrackElement*         getSymmetric           ();
      virtual TrackElements         getPerpandiculars      ();
      virtual size_t                getPerpandicularsBound ( set<TrackElement*>& );
    // Mutators.
      virtual void                  setTrack               ( Track* );
      virtual void                  setSymmetric           ( TrackElement* );
      virtual void                  setPriorityLock        ( bool state );
      virtual void                  forcePriority          ( float );
      virtual void                  computePriority        ();
      virtual void                  computeAlignedPriority ();
      virtual void                  updateFreedomDegree    ();
      virtual void                  swapTrack              ( TrackElement* );
      virtual void                  reschedule             ( uint32_t level );
      virtual void                  invalidate             ();
      virtual void                  revalidate             ();
      virtual void                  updatePPitch           ();
      virtual void                  forcePositions         ( const Interval& freeSpan );
      virtual void                  forcePositions         ( DbU::Unit source, DbU::Unit target );
      virtual void                  setAxis                ( DbU::Unit, Flags flags );
      virtual TrackElement*         promoteToPref          ();
      virtual bool                  makeDogleg             ();
      virtual bool                  makeDogleg             ( Anabatic::GCell*
                                                           , AutoSegment* breakSegment
                                                           , TrackElement*& perpandicular
                                                           , TrackElement*& parallel
                                                           , Flags );
      virtual bool                  makeDogleg             ( Interval
                                                           , TrackElement*& perpandicular
                                                           , TrackElement*& parallel
                                                           , Flags );
      virtual void                  _postDoglegs           ( TrackElement*& perpandicular, TrackElement*& parallel );
      virtual bool                  moveAside              ( Flags );
      virtual bool                  slacken                ( Flags flags=Flags::NoFlags );
      virtual bool                  moveUp                 ( Flags );
      virtual bool                  moveDown               ( Flags );
      virtual void                  reduce                 ();
#if THIS_IS_DISABLED
      virtual void                  desalignate            ();
#endif
      virtual bool                  _check                 () const;
      virtual Record*               _getRecord             () const;
      virtual string                _getString             () const;
      virtual string                _getTypeName           () const;

    protected:
    // Attributes.
      static size_t         _allocateds;
             AutoSegment*   _base;
             TrackSegment*  _symmetric;
             unsigned long  _freedomDegree;
             DbU::Unit      _ppitch;
             DataNegociate* _data;
             float          _priority;
             uint32_t       _flags; 

    protected:
    // Constructors & Destructors.
                            TrackSegment ( AutoSegment*, Track* ) ;
      virtual              ~TrackSegment ();
      virtual void          _postCreate  ();
      virtual void          _preDestroy  ();
    private:
                            TrackSegment ( const TrackSegment& );
              TrackSegment& operator=    ( const TrackSegment& );
      
  };


  inline bool  TrackSegment::CompareById::operator() ( const TrackSegment* lhs, const TrackSegment* rhs ) const
  { return lhs->getId() < rhs->getId(); }


  typedef  set<TrackSegment*,TrackSegment::CompareById>  TrackSegmentSet;


// -------------------------------------------------------------------
// Class  :  "GCellsSegments".

  class GCellsSegments {
    public:
      typedef  std::vector< std::pair<GCell*, AutoSegment*> >  GCells;
    public:
      static const size_t    CacheSize   = 2048;
      static const size_t    npos        = std::numeric_limits<size_t>::max();
      static const uint32_t  Initialized = (1 << 0);
      static const uint32_t  ShortLived  = (1 << 1);
    public:
      static        GCellsSegments&  create          ( const TrackElement*, uint32_t flags );
             inline bool             empty           () const;
             inline size_t           size            () const;
             inline TrackSegment*    seed            () const;
             inline GCell*           gcellAt         ( int32_t ) const;
             inline AutoSegment*     segmentAt       ( int32_t ) const;
             inline AutoSegment*     segmentUnder    ( GCell* ) const;
             inline size_t           find            ( GCell* ) const;
      static inline void             clearCache      ();
    private:                         
             inline                  GCellsSegments  ( const TrackElement* seed = nullptr );
                                     GCellsSegments  ( const GCellsSegments& ) = delete;
                    GCellsSegments&  operator=       ( const GCellsSegments& ) = delete;
             inline bool             _isInitialized  () const;
             inline void             _lazyInitialize () const;
             inline void             _setSeed        ( const TrackElement* );
                    void             _initialize     ();
             inline void             _clear          ();
    private:
            uint32_t      _flags;
      const TrackSegment* _segment;
            GCells        _gcells;
    private:
      static std::vector<GCellsSegments*>  _pool;
      static GCellsSegments                _shortLived;
  };


  inline GCellsSegments::GCellsSegments ( const TrackElement* segment )
    : _flags  (0)
    , _segment(dynamic_cast<const TrackSegment*>(segment))
    , _gcells ()
  { }


  inline size_t        GCellsSegments::size            () const { _lazyInitialize(); return _gcells.size(); }
  inline bool          GCellsSegments::empty           () const { _lazyInitialize(); return _gcells.empty(); }
  inline TrackSegment* GCellsSegments::seed            () const { return const_cast<TrackSegment*>( _segment ); }
  inline bool          GCellsSegments::_isInitialized  () const { return _flags & Initialized; }
  inline void          GCellsSegments::_lazyInitialize () const { if (_segment and not _isInitialized()) const_cast<GCellsSegments*>(this)->_initialize();  }
  inline void          GCellsSegments::_setSeed        ( const TrackElement* seed ) { _clear(); _segment = dynamic_cast<const TrackSegment*>( seed ); }

  inline GCell* GCellsSegments::gcellAt ( int32_t index ) const
  {
    _lazyInitialize();
    if (index < 0) index += _gcells.size();
    if ((index < 0) or (index >= (int32_t)_gcells.size())) return nullptr;
    return _gcells[(uint32_t)index].first;
  }

  inline AutoSegment* GCellsSegments::segmentAt ( int32_t index ) const
  {
    _lazyInitialize();
    if (index < 0) index += _gcells.size();
    if ((index < 0) or (index >= (int32_t)_gcells.size())) return nullptr;
    return _gcells[(uint32_t)index].second;
  }

  inline AutoSegment* GCellsSegments::segmentUnder ( GCell* gcell ) const
  {
    _lazyInitialize();
    for ( size_t i=0 ; i<_gcells.size() ; ++i ) {
      if (_gcells[i].first == gcell) return _gcells[i].second;
    }
    return nullptr;
  }

  inline size_t  GCellsSegments::find ( GCell* gcell ) const
  {
    _lazyInitialize();
    for ( size_t i=0 ; i<_gcells.size() ; ++i ) {
      if (_gcells[i].first == gcell) return i;
    }
    return npos;
  }

  inline void  GCellsSegments::_clear ()
  {
    _flags   = 0;
    _segment = nullptr;
    _gcells.clear();
  }

  inline void  GCellsSegments::clearCache ()
  {
    _shortLived._clear();
    for ( auto& entry : _pool ) {
      if (entry) entry->_clear();
    }
  }


  

}  // Katana namespace.


INSPECTOR_P_SUPPORT(Katana::TrackSegment);
