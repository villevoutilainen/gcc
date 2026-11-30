// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
#include <contracts>
import conveyor_spliced;

void f3 () conveyor { A a{}; }	// { dg-error "default member initializer for 'A@conveyor_spliced::p'" }
void f5 () conveyor { Ok o{}; }
int f1 () conveyor { return g (); }	// { dg-error "default argument for 'x' of 'int g@conveyor_spliced\\(int\\)'" }
int f2 () conveyor { return S{}.m (); }	// { dg-error "default argument for 'x' of 'int S@conveyor_spliced::m\\(int\\)'" }
int plain () { A a{}; return g () + S{}.m (); }	// nothing to check outside conveyor functions
