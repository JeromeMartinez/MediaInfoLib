/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Information about Netpbm files (PBM, PGM, PPM, PAM, PFM)
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#ifndef MediaInfo_File_NetpbmH
#define MediaInfo_File_NetpbmH
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "MediaInfo/File__Analyze.h"
//---------------------------------------------------------------------------

namespace MediaInfoLib
{

//***************************************************************************
// Class File_Netpbm
//***************************************************************************

class File_Netpbm : public File__Analyze
{
public :
    File_Netpbm();

private :
    //Buffer - File header
    bool FileHeader_Begin();

    //Buffer - Per element
    void Header_Parse();
    void Data_Parse();

    //Header scan
    enum scan_status
    {
        Scan_Ok,
        Scan_NeedMoreData,
        Scan_Invalid,
    };
    struct token
    {
        size_t      Begin;
        size_t      End;
        const char* Name;
    };
    scan_status Scan(const int8u* Data, size_t Size);
    scan_status Scan_Pnm(const int8u* Data, size_t Size);
    scan_status Scan_Pam(const int8u* Data, size_t Size);

    //Temp
    std::vector<token> Tokens;
    std::string TuplType;
    int64u Width;
    int64u Height;
    int64u Depth;
    int64u MaxVal;
    int64u Data_Size;
    size_t Scan_Size;
    int8u Type;
    bool LittleEndian;
};

} //NameSpace

#endif
