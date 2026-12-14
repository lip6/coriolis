// -*- C++ -*-
//
// This file is part of the Coriolis Software.
// Copyright (c) UPMC/LIP6 2014-2018, All Rights Reserved
//
// +-----------------------------------------------------------------+ 
// |                   C O R I O L I S                               |
// |   E t e s i a n  -  A n a l y t i c   P l a c e r               |
// |                                                                 |
// |  Author      :                    Jean-Paul CHAPUT              |
// |  E-mail      :       Jean-Paul.Chaput@asim.lip6.fr              |
// | =============================================================== |
// |  C++ Module  :  "./PyEtesianEngine.cpp"                         |
// +-----------------------------------------------------------------+


#include "hurricane/isobar/PyBox.h"
#include "hurricane/isobar/PyCell.h"
#include "hurricane/isobar/PyInstance.h"
#include "hurricane/Cell.h"
#include "hurricane/viewer/ExceptionWidget.h"
#include "hurricane/viewer/PyCellViewer.h"
#include "etesian/PyEtesianEngine.h"
#include "etesian/ScanChain.h"

# undef   ACCESS_OBJECT
# undef   ACCESS_CLASS
# define  ACCESS_OBJECT            _baseObject._object
# define  ACCESS_CLASS(_pyObject)  &(_pyObject->_baseObject)
#define   METHOD_HEAD(function)    GENERIC_METHOD_HEAD(EtesianEngine,etesian,function)


namespace  Etesian {

  using std::cerr;
  using std::endl;
  using std::hex;
  using std::ostringstream;
  using Hurricane::tab;
  using Hurricane::Exception;
  using Hurricane::Bug;
  using Hurricane::Error;
  using Hurricane::Warning;
  using Hurricane::ExceptionWidget;
  using Isobar::ProxyProperty;
  using Isobar::ProxyError;
  using Isobar::ConstructorError;
  using Isobar::HurricaneError;
  using Isobar::HurricaneWarning;
  using Isobar::getPyHash;
  using Isobar::ParseOneArg;
  using Isobar::ParseTwoArg;
  using Isobar::EntityCast;
  using Isobar::PyBox;
  using Isobar::PyTypeBox;
  using Isobar::PyCell;
  using Isobar::PyCell_Link;
  using Isobar::PyTypeCell;
  using Isobar::PyInstance;
  using Isobar::PyInstance_Link;
  using Isobar::PyTypeInstance;
  using Isobar::PyCellViewer;
  using Isobar::PyTypeCellViewer;
  using CRL::PyToolEngine;


extern "C" {

#if defined(__PYTHON_MODULE__)


// +=================================================================+
// |          "PyEtesianEngine" Python Module Code Part              |
// +=================================================================+


  DirectVoidMethod(EtesianEngine,etesian,setDefaultAb)
  DirectVoidMethod(EtesianEngine,etesian,resetPlacement)
  DirectVoidMethod(EtesianEngine,etesian,clearColoquinte)
  DirectVoidMethod(EtesianEngine,etesian,flattenPower)
  DirectVoidMethod(EtesianEngine,etesian,toHurricane)
  DirectGetUIntAttribute   (PyEtesianEngine_doHFNS          ,doHFNS          ,PyEtesianEngine,EtesianEngine)
  DirectSetLongAttribute   (PyEtesianEngine_setFixedAbHeight,setFixedAbHeight,PyEtesianEngine,EtesianEngine)
  DirectSetLongAttribute   (PyEtesianEngine_setFixedAbWidth ,setFixedAbWidth ,PyEtesianEngine,EtesianEngine)
  DirectSetDoubleAttribute (PyEtesianEngine_setSpaceMargin  ,setSpaceMargin  ,PyEtesianEngine,EtesianEngine)
  DirectSetDoubleAttribute (PyEtesianEngine_setDensityVariation,setDensityVariation ,PyEtesianEngine,EtesianEngine)
  DirectSetDoubleAttribute (PyEtesianEngine_setAspectRatio  ,setAspectRatio  ,PyEtesianEngine,EtesianEngine)
  DirectGetLongAttribute   (PyEtesianEngine_getFixedAbHeight,getFixedAbHeight,PyEtesianEngine,EtesianEngine)
  DirectGetLongAttribute   (PyEtesianEngine_getFixedAbWidth ,getFixedAbWidth ,PyEtesianEngine,EtesianEngine)
  DirectSetCStringAttribute(PyEtesianEngine_exclude         ,exclude         ,PyEtesianEngine,EtesianEngine)


  static PyObject* PyEtesianEngine_get ( PyObject*, PyObject* args )
  {
    cdebug_log(34,0) << "PyEtesianEngine_get()" << endl;

    EtesianEngine* etesian = NULL;
    
    HTRY
    PyObject* arg0;

    if (not ParseOneArg("Etesian.get", args, CELL_ARG, &arg0)) return NULL;
    etesian = EtesianEngine::get(PYCELL_O(arg0));
    HCATCH

    return PyEtesianEngine_Link(etesian);
  }


  static PyObject* PyEtesianEngine_create ( PyObject*, PyObject* args )
  {
    cdebug_log(34,0) << "PyEtesianEngine_create()" << endl;

    EtesianEngine* etesian = NULL;
    
    HTRY
    PyObject* arg0;

    if (not ParseOneArg("Etesian.create", args, CELL_ARG, &arg0)) return NULL;

    Cell* cell = PYCELL_O(arg0);
    etesian = EtesianEngine::get(cell);

    if (etesian == NULL) {
      etesian = EtesianEngine::create(cell);
    //if (cmess1.enabled())
    //  etesian->getEtesianConfiguration()->print(cell);
    } else
      cerr << Warning("%s already has a Etesian engine.",getString(cell).c_str()) << endl;
    HCATCH

    return PyEtesianEngine_Link(etesian);
  }


  static PyObject* PyEtesianEngine_setViewer ( PyEtesianEngine* self, PyObject* args )
  {
    cdebug_log(34,0) << "PyEtesianEngine_setViewer ()" << endl;

    HTRY
      METHOD_HEAD( "EtesianEngine.setViewer()" )
  
      PyObject* pyViewer = NULL;
      if (not PyArg_ParseTuple(args,"O:EtesianEngine.setViewer()",&pyViewer)) {
        PyErr_SetString( ConstructorError, "Bad parameters given to EtesianEngine.setViewer()." );
        return NULL;
      }
      if (IsPyCellViewer(pyViewer)) {
        etesian->setViewer( PYCELLVIEWER_O(pyViewer) );
      }
    HCATCH

    Py_RETURN_NONE;
  }


  static PyObject* PyEtesianEngine_selectBloat ( PyEtesianEngine* self, PyObject* args )
  {
    cdebug_log(34,0) << "PyEtesianEngine_selectBloat ()" << endl;

    HTRY
      METHOD_HEAD( "EtesianEngine.selectBloat()" )
  
      const char* profile = NULL;
      if (not PyArg_ParseTuple(args,"s:EtesianEngine.selectBloat()",&profile)) {
        PyErr_SetString( ConstructorError, "Bad parameters given to EtesianEngine.selectBloat()." );
        return NULL;
      }
      etesian->selectBloat( profile );
    HCATCH

    Py_RETURN_NONE;
  }


  static PyObject* PyEtesianEngine_setBlock ( PyEtesianEngine *self, PyObject* args )
  {
    cdebug_log(34,0) << "PyEtesianEngine_setBlock()" << endl;
    HTRY
      METHOD_HEAD ( "EtesianEngine.setBlock()" )
      PyInstance* pyInstance = NULL;
      if (not ParseOneArg("EtesianEngine.setBlock",args,INST_ARG,(PyObject**)&pyInstance) )
        return NULL;
      Instance* instance = dynamic_cast<Instance*>( EntityCast((PyObject*)pyInstance) );
      if (not instance) {
        PyErr_SetString( ConstructorError, "EtesianEngine.setBlock(): Parameter is not an Instance." );
        return NULL;
      }
      etesian->setBlock( instance );
    HCATCH
    Py_RETURN_NONE;
  }


  static PyObject* PyEtesianEngine_setPlaceArea ( PyEtesianEngine *self, PyObject* args )
  {
    cdebug_log(34,0) << "EtesianEngine.setPLaceArea()" << endl;
    HTRY
      METHOD_HEAD ( "EtesianEngine.setPLaceArea()" )
      PyBox* pyBox;
      if (not PyArg_ParseTuple(args,"O!:EtesianEngine.setPLaceArea", &PyTypeBox, &pyBox)) {
        PyErr_SetString( ConstructorError, "EtesianEngine.setPlaceArea(): Parameter is not an Box." );
        return NULL;
      }
      etesian->setPlaceArea( *PYBOX_O(pyBox) );
    HCATCH
    Py_RETURN_NONE;
  }


  static PyObject* PyEtesianEngine_place ( PyEtesianEngine* self )
  {
    cdebug_log(34,0) << "PyEtesianEngine_place()" << endl;
    HTRY
    METHOD_HEAD("EtesianEngine.place()")
    if (etesian->getViewer()) {
      if (ExceptionWidget::catchAllWrapper( std::bind(&EtesianEngine::place,etesian) )) {
        PyErr_SetString( HurricaneError, "EtesianEngine::place() has thrown an exception (C++)." );
        return NULL;
      }
    } else {
      etesian->place();
    }
    HCATCH
    Py_RETURN_NONE;
  }


  static PyObject* PyEtesianEngine_placeGlobal ( PyEtesianEngine* self )
  {
    cdebug_log(34,0) << "PyEtesianEngine_placeGlobal()" << endl;
    bool done = false;
    HTRY
    METHOD_HEAD("EtesianEngine.placeGlobal()")
    if (etesian->getViewer()) {
      if (ExceptionWidget::catchAllWrapper( [&]() { done = etesian->placeGlobal(); } )) {
        PyErr_SetString( HurricaneError, "EtesianEngine::placeGlobal() has thrown an exception (C++)." );
        return NULL;
      }
    } else {
      done = etesian->placeGlobal();
    }
    HCATCH
    if (done) Py_RETURN_TRUE;
    Py_RETURN_FALSE;
  }


  static PyObject* PyEtesianEngine_placeLegalize ( PyEtesianEngine* self )
  {
    cdebug_log(34,0) << "PyEtesianEngine_placeLegalize()" << endl;
    bool done = false;
    HTRY
    METHOD_HEAD("EtesianEngine.placeLegalize()")
    if (etesian->getViewer()) {
      if (ExceptionWidget::catchAllWrapper( [&]() { done = etesian->placeLegalize(); } )) {
        PyErr_SetString( HurricaneError, "EtesianEngine::placeLegalize() has thrown an exception (C++)." );
        return NULL;
      }
    } else {
      done = etesian->placeLegalize();
    }
    HCATCH
    if (done) Py_RETURN_TRUE;
    Py_RETURN_FALSE;
  }


  static PyObject* PyEtesianEngine_addTrackAvoid ( PyEtesianEngine *self, PyObject* args )
  {
    cdebug_log(34,0) << "EtesianEngine.addTrackAvoid()" << endl;
    HTRY
      METHOD_HEAD ( "EtesianEngine.addTrackAvoid()" )
      PyBox* pyBox;
      if (not PyArg_ParseTuple(args,"O!:EtesianEngine.addTrackAvoid", &PyTypeBox, &pyBox)) {
        PyErr_SetString( ConstructorError, "EtesianEngine.addTrackAvoid(): Parameter is not an Box." );
        return NULL;
      }
      etesian->addTrackAvoid( *PYBOX_O(pyBox) );
    HCATCH
    Py_RETURN_NONE;
  }

  static PyObject* PyEtesianEngine_insertCellNear ( PyEtesianEngine *self, PyObject* args )
  {
    cdebug_log(34,0) << "EtesianEngine.insertCellNear()" << endl;
    Instance* instance = NULL;
    HTRY
      METHOD_HEAD ( "EtesianEngine.insertCellNear()" )
      PyCell*   pyCell = NULL;
      char*     name   = NULL;
      PyBox*    pyBox  = NULL;
      long long xHint  = 0;
      if (not PyArg_ParseTuple( args, "O!sO!L:EtesianEngine.insertCellNear"
                              , &PyTypeCell, &pyCell, &name, &PyTypeBox, &pyBox, &xHint )) {
        PyErr_SetString( ConstructorError, "EtesianEngine.insertCellNear(): Parameters must be (Cell, str, Box, int)." );
        return NULL;
      }
      instance = etesian->insertCellNear( PYCELL_O(pyCell), name, *PYBOX_O(pyBox), (DbU::Unit)xHint );
    HCATCH
    if (not instance) Py_RETURN_NONE;
    return PyInstance_Link( instance );
  }

  // Standart Accessors (Attributes).
  // DirectVoidMethod(EtesianEngine,etesian,runNegociate)
  // DirectGetBoolAttribute(PyEtesianEngine_getToolSuccess,getToolSuccess,PyEtesianEngine,EtesianEngine)

  // Standart Destroy (Attribute).
  DBoDestroyAttribute(PyEtesianEngine_destroy,PyEtesianEngine)
 static PyObject* PyEtesianEngine_orderScanChain ( PyEtesianEngine* self, PyObject* args )
 {
   cdebug_log(34,0) << "PyEtesianEngine_orderScanChain()" << endl;
 
   HTRY
     METHOD_HEAD( "EtesianEngine.orderScanChain()" )
 
     PyObject* xs_obj = NULL;
     PyObject* ys_obj = NULL;
 
     long long start_x = 0;
     long long start_y = 0;
     long long end_x   = 0;
     long long end_y   = 0;
 
     if (not PyArg_ParseTuple(args,"OOLLLL:EtesianEngine.orderScanChain()"
                                  ,&xs_obj
                                  ,&ys_obj
                                  ,&start_x
                                  ,&start_y
                                  ,&end_x
                                  ,&end_y)) {
       PyErr_SetString( ConstructorError
                      , "Bad parameters given to EtesianEngine.orderScanChain()." );
       return NULL;
     }
 
     if (not PyList_Check(xs_obj) or not PyList_Check(ys_obj)) {
       PyErr_SetString( ConstructorError
                      , "EtesianEngine.orderScanChain(): xs and ys must be Python lists." );
       return NULL;
     }
 
     Py_ssize_t n = PyList_Size(xs_obj);
 
     if (PyList_Size(ys_obj) != n) {
       PyErr_SetString( ConstructorError
                      , "EtesianEngine.orderScanChain(): xs and ys must have the same size." );
       return NULL;
     }
 
     std::vector<int64_t> xs;
     std::vector<int64_t> ys;
 
     xs.reserve((size_t)n);
     ys.reserve((size_t)n);
 
     for (Py_ssize_t i = 0; i < n; ++i) {
       PyObject* pyx = PyList_GetItem(xs_obj, i);
       PyObject* pyy = PyList_GetItem(ys_obj, i);
 
       long long x = PyLong_AsLongLong(pyx);
       if (PyErr_Occurred()) return NULL;
 
       long long y = PyLong_AsLongLong(pyy);
       if (PyErr_Occurred()) return NULL;
 
       xs.push_back((int64_t)x);
       ys.push_back((int64_t)y);
     }
 
     std::vector<int> order = Etesian::orderScanChain(
         xs,
         ys,
         (int64_t)start_x,
         (int64_t)start_y,
         (int64_t)end_x,
         (int64_t)end_y
     );
 
     PyObject* pyOrder = PyList_New((Py_ssize_t)order.size());
 
     if (pyOrder == NULL) return NULL;
 
     for (Py_ssize_t i = 0; i < (Py_ssize_t)order.size(); ++i) {
       PyObject* pyIndex = PyLong_FromLong(order[(size_t)i]);
 
       if (pyIndex == NULL) {
         Py_DECREF(pyOrder);
         return NULL;
       }
 
       PyList_SetItem(pyOrder, i, pyIndex);
     }
 
     return pyOrder;
   HCATCH
 
   return NULL;
 }
 static PyObject* PyEtesianEngine_chainLengthFromOrder ( PyEtesianEngine* self, PyObject* args )
 {
   cdebug_log(34,0) << "PyEtesianEngine_chainLengthFromOrder()" << endl;
 
   HTRY
     METHOD_HEAD( "EtesianEngine.chainLengthFromOrder()" )
 
     PyObject* order_obj = NULL;
     PyObject* xs_obj    = NULL;
     PyObject* ys_obj    = NULL;
 
     long long start_x = 0;
     long long start_y = 0;
     long long end_x   = 0;
     long long end_y   = 0;
 
     if (not PyArg_ParseTuple(args,"OOOLLLL:EtesianEngine.chainLengthFromOrder()"
                                  ,&order_obj
                                  ,&xs_obj
                                  ,&ys_obj
                                  ,&start_x
                                  ,&start_y
                                  ,&end_x
                                  ,&end_y)) {
       PyErr_SetString( ConstructorError
                      , "Bad parameters given to EtesianEngine.chainLengthFromOrder()." );
       return NULL;
     }
 
     if (not PyList_Check(order_obj) or not PyList_Check(xs_obj) or not PyList_Check(ys_obj)) {
       PyErr_SetString( ConstructorError
                      , "EtesianEngine.chainLengthFromOrder(): parameters must be Python lists." );
       return NULL;
     }
 
     Py_ssize_t nOrder = PyList_Size(order_obj);
     Py_ssize_t nXs    = PyList_Size(xs_obj);
     Py_ssize_t nYs    = PyList_Size(ys_obj);
 
     if (nXs != nYs) {
       PyErr_SetString( ConstructorError
                      , "EtesianEngine.chainLengthFromOrder(): xs and ys must have the same size." );
       return NULL;
     }
 
     std::vector<int>     order;
     std::vector<int64_t> xs;
     std::vector<int64_t> ys;
 
     order.reserve((size_t)nOrder);
     xs.reserve((size_t)nXs);
     ys.reserve((size_t)nYs);
 
     for (Py_ssize_t i = 0; i < nOrder; ++i) {
       PyObject* pyIndex = PyList_GetItem(order_obj, i);
 
       long value = PyLong_AsLong(pyIndex);
       if (PyErr_Occurred()) return NULL;
 
       order.push_back((int)value);
     }
 
     for (Py_ssize_t i = 0; i < nXs; ++i) {
       PyObject* pyx = PyList_GetItem(xs_obj, i);
       PyObject* pyy = PyList_GetItem(ys_obj, i);
 
       long long x = PyLong_AsLongLong(pyx);
       if (PyErr_Occurred()) return NULL;
 
       long long y = PyLong_AsLongLong(pyy);
       if (PyErr_Occurred()) return NULL;
 
       xs.push_back((int64_t)x);
       ys.push_back((int64_t)y);
     }
 
     int64_t length = Etesian::chainLengthFromOrder(
         order,
         xs,
         ys,
         (int64_t)start_x,
         (int64_t)start_y,
         (int64_t)end_x,
         (int64_t)end_y
     );
 
     return PyLong_FromLongLong((long long)length);
   HCATCH
 
   return NULL;
 }
 
  PyMethodDef PyEtesianEngine_Methods[] =
    { { "get"               , (PyCFunction)PyEtesianEngine_get               , METH_VARARGS|METH_STATIC
                            , "Returns the Etesian engine attached to the Cell, None if there isn't." }
    , { "create"            , (PyCFunction)PyEtesianEngine_create            , METH_VARARGS|METH_STATIC
                            , "Create an Etesian engine on this cell." }
    , { "exclude"           , (PyCFunction)PyEtesianEngine_exclude           , METH_VARARGS
                            , "Add the specified net to the exclusion list." }
    , { "getFixedAbHeight"  , (PyCFunction)PyEtesianEngine_getFixedAbHeight  , METH_NOARGS
                            , "Returns the forced abutment box height." }
    , { "getFixedAbWidth"   , (PyCFunction)PyEtesianEngine_getFixedAbWidth   , METH_NOARGS
                            , "Returns the forced abutment box width." }
    , { "setViewer"         , (PyCFunction)PyEtesianEngine_setViewer         , METH_VARARGS
                            , "Associate a Viewer to this EtesianEngine." }
    , { "selectBloat"       , (PyCFunction)PyEtesianEngine_selectBloat       , METH_VARARGS
                            , "Select the Cell bloating profile." }
    , { "setBlock"          , (PyCFunction)PyEtesianEngine_setBlock          , METH_VARARGS
                            , "Set the sub-block (Instance) to place." }
    , { "setPlaceArea"      , (PyCFunction)PyEtesianEngine_setPlaceArea      , METH_VARARGS
                            , "Set the sub-area into wich place the cells." }
    , { "setDefaultAb"      , (PyCFunction)PyEtesianEngine_setDefaultAb      , METH_NOARGS
                            , "Compute and set the abutment box using the aspect ratio and the space margin." }
    , { "setFixedAbHeight"  , (PyCFunction)PyEtesianEngine_setFixedAbHeight  , METH_VARARGS
                            , "Use this height when computing the size of the default abutment box (disable aspect ratio)." }
    , { "setFixedAbWidth"   , (PyCFunction)PyEtesianEngine_setFixedAbWidth   , METH_VARARGS
                            , "Use this width when computing the size of the default abutment box (disable aspect ratio)." }
    , { "setSpaceMargin"    , (PyCFunction)PyEtesianEngine_setSpaceMargin    , METH_VARARGS
                            , "Override the configuration space margin parameter value." }
    , { "setDensityVariation"   , (PyCFunction)PyEtesianEngine_setDensityVariation, METH_VARARGS
                            , "Override the configuration density variation parameter value." }
    , { "setAspectRatio"    , (PyCFunction)PyEtesianEngine_setAspectRatio    , METH_VARARGS
                            , "Override the configuration aspect ratio parameter value." }
    , { "resetPlacement"    , (PyCFunction)PyEtesianEngine_resetPlacement    , METH_NOARGS
                            , "Compute and set the abutment box using the aspect ratio and the space margin." }
    , { "clearColoquinte"   , (PyCFunction)PyEtesianEngine_clearColoquinte   , METH_NOARGS
                            , "De-allocate the Coloquinte related data structures." }
    , { "place"             , (PyCFunction)PyEtesianEngine_place             , METH_NOARGS
                            , "Run the placer (Etesian)." }
    , { "placeGlobal"       , (PyCFunction)PyEtesianEngine_placeGlobal       , METH_NOARGS
                            , "Run the global placement only (first half of place()), return False if nothing was placed." }
    , { "placeLegalize"     , (PyCFunction)PyEtesianEngine_placeLegalize     , METH_NOARGS
                            , "Legalize and detail place, after placeGlobal() (second half of place()), return False if nothing was placed." }
    , { "flattenPower"      , (PyCFunction)PyEtesianEngine_flattenPower      , METH_NOARGS
                            , "Build abstract interface in top cell for supply & blockages." }
    , { "doHFNS"            , (PyCFunction)PyEtesianEngine_doHFNS            , METH_NOARGS
                            , "Perform the high fanout net synthesis." }
    , { "addTrackAvoid"     , (PyCFunction)PyEtesianEngine_addTrackAvoid     , METH_VARARGS
                            , "Mark a vertical track under which no terminal should be present." }
    , { "toHurricane"       , (PyCFunction)PyEtesianEngine_toHurricane       , METH_NOARGS
                            , "Build the Hurricane post-placement manipulation structure." }
    , { "insertCellNear"    , (PyCFunction)PyEtesianEngine_insertCellNear    , METH_VARARGS
                            , "Insert a cell in a feed close to xHint, inside area (after toHurricane())." }
    , { "destroy"           , (PyCFunction)PyEtesianEngine_destroy           , METH_NOARGS
                            , "Destroy the associated hurricane object. The python object remains." }
    , { "orderScanChain"   , (PyCFunction)PyEtesianEngine_orderScanChain   , METH_VARARGS
                    , "Order scan chain from xs/ys coordinates, a start point and an end point." }
    , { "chainLengthFromOrder", (PyCFunction)PyEtesianEngine_chainLengthFromOrder, METH_VARARGS
                    , "Compute scan chain length from an order, xs/ys coordinates, start point and end point." }
    , {NULL, NULL, 0, NULL} /* sentinel */
    };


  DBoDeleteMethod(EtesianEngine)
  PyTypeObjectLinkPyType(EtesianEngine)


#else  // End of Python Module Code Part.


// +=================================================================+
// |           "PyEtesianEngine" Shared Library Code Part            |
// +=================================================================+


  // Link/Creation Method.
  PyTypeInheritedObjectDefinitions(EtesianEngine,PyToolEngine)
  DBoLinkCreateMethod(EtesianEngine)


  extern void  PyEtesianEngine_postModuleInit ()
  {
    //PyObject* constant;
    //LoadObjectConstant(PyTypeEtesianEngine.tp_dict,EtesianEngine::SlowMotion,"SlowMotion");
  }


#endif  // Shared Library Code Part.

}  // extern "C".

}  // Etesian namespace.
 
