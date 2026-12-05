/*

  ReImagined: helpers shared by the F0-3 registries.

  Registration happens from static objects in the feature's own .cpp file,
  so adding a feature never edits a central list. That works because every
  every .cpp under uplink/src is compiled straight into the uplink executable (see
  CMakeLists.txt). If game code is ever moved into a static library, link
  it with whole-archive or the registrations will be dropped.

  */

#ifndef _included_reimagined_registrar_h
#define _included_reimagined_registrar_h

#define RI_CONCAT_INNER(a,b)    a##b
#define RI_CONCAT(a,b)          RI_CONCAT_INNER(a,b)
#define RI_UNIQUE_NAME(prefix)  RI_CONCAT(prefix, __LINE__)

// Number of problems (duplicate keys, ids outside reserved ranges, bad
// arguments) found while registering. Each one is also printed to stdout
// when it happens. Tests assert this is zero.
int  RiRegistryProblemCount ();
void RiRegistryReportProblem ( const char *registry, const char *fmt, ... );

#endif
