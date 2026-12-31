// -*- C++ -*-
//
// This file is part of the Coriolis Software.
// Copyright (c) UPMC 2019-2019, All Rights Reserved
//
// +-----------------------------------------------------------------+ 
// |                   C O R I O L I S                               |
// |           H u r r i c a n e   A n a l o g                       |
// |                                                                 |
// |  Authors     :                    Jean-Paul Chaput              |
// |  E-mail      :            Jean-Paul.Chaput@lip6.fr              |
// | =============================================================== |
// |  C++ Module  :  "./ResistorFamily.cpp"                          |
// +-----------------------------------------------------------------+


#include <algorithm>
#include <limits>
#include "hurricane/DataBase.h"
#include "hurricane/Technology.h"
#include "hurricane/PhysicalRule.h"
#include "hurricane/analog/MetaResistor.h"
#include "hurricane/analog/ResistorFamily.h"

namespace Analog {


  ResistorFamily::ResistorFamily ( Library* library, const Name& name, const Type& type )
    : Super             (library,name)
    , _type             (type)
    , _referenceResistor(NULL)
    , _w                (NULL) 
    , _l                (NULL)
    , _r                (NULL)
    , _bends            (NULL)
  { }
  
  
  void  ResistorFamily::_postCreate ( const Name& deviceName )
  {
    Super::_postCreate(deviceName);
  
    // These are parameter storage bounds, not design rules. In particular
    // L=0 is the sentinel for resistance-based length synthesis. The
    // layout generator validates physical dimensions against the PDK.
    const DbU::Unit step = DbU::grid(1);
    const DbU::Unit storageMax = std::min<DbU::Unit>(DbU::Max, std::numeric_limits<long>::max());
    const DbU::Unit maxOnGrid = storageMax - storageMax % step;

    _w     = addStepParameter      ( "W"    , 0, maxOnGrid, step );
    _l     = addStepParameter      ( "L"    , 0, maxOnGrid, step );
    _r     = addFloatParameter     ( "R"    );
    _bends = addFormFactorParameter( "bends", 0, 10 );
  }


}  // Analog namespace.
