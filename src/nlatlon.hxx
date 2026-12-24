// $Id: nlatlon.hxx,v 1.3 2000/02/04 23:39:56 cnidr Exp $
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1994. 

Permission to use, copy, modify, distribute, and sell this software and
its documentation, in whole or in part, for any purpose is hereby granted
without fee, provided that

1. The above copyright notice and this permission notice appear in all
copies of the software and related documentation. Notices of copyright
and/or attribution which appear at the beginning of any file included in
this distribution must remain intact. 

2. Users of this software agree to make their best efforts (a) to return
to MCNC any improvements or extensions that they make, so that these may
be included in future releases; and (b) to inform MCNC/CNIDR of noteworthy
uses of this software. 

3. The names of MCNC and Clearinghouse for Networked Information Discovery
and Retrieval may not be used in any advertising or publicity relating to
the software without the specific, prior written permission of MCNC/CNIDR. 

THE SOFTWARE IS PROVIDED "AS-IS" AND WITHOUT WARRANTY OF ANY KIND,
EXPRESS, IMPLIED OR OTHERWISE, INCLUDING WITHOUT LIMITATION, ANY WARRANTY
OF MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE. 

IN NO EVENT SHALL MCNC/CNIDR BE LIABLE FOR ANY SPECIAL, INCIDENTAL,
INDIRECT OR CONSEQUENTIAL DAMAGES OF ANY KIND, OR ANY DAMAGES WHATSOEVER
RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER OR NOT ADVISED OF THE
POSSIBILITY OF DAMAGE, AND ON ANY THEORY OF LIABILITY, ARISING OUT OF OR
IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE. 
************************************************************************/

/*@@@
File:		nlatlon.hxx
Version:	1.00
$Revision: 1.3 $
Description:	Utility functions for longitude and latitude
Author:		Archie Warnock (warnock@awcubed.com), A/WWW Enterprises
@@@*/

#ifndef NLATLON_HXX
#define NLATLON_HXX

// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// ParseLatToNum/ParseLonToNum convert a "12.5N"/"98.2W"-style string
// term to a signed latitude (-90..90) or a 0..360 longitude
// (>=180 for west), returning the matching *ERROR sentinel below on a
// malformed term. See the doc comments above each definition in
// nlatlon.cxx for the exact grammar.
/// Turns a latitude such as "12.5N" into a number from -90 to 90, or gives
/// LatERROR.
double ParseLatToNum(char * Term);
/// Turns a longitude such as "98.2W" into a number from 0 to 360, counted
/// to the east, or gives LonERROR.
double ParseLonToNum(char * Term);
#define LatERROR -99.0
#define LonERROR -99.0

#endif
