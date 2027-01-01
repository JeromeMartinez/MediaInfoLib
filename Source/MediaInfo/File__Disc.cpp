/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//---------------------------------------------------------------------------
// Pre-compilation
#include "MediaInfo/PreComp.h"
#ifdef __BORLANDC__
    #pragma hdrstop
#endif
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "MediaInfo/Setup.h"
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#if defined(MEDIAINFO_BDMV_YES) || defined(MEDIAINFO_DVDV_YES) || defined(MEDIAINFO_ISO9660_YES)
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "MediaInfo/File__Disc.h"
#include "MediaInfo/MediaInfo_Config_MediaInfo.h"
#include "MediaInfo/MediaInfo_Internal.h"
//---------------------------------------------------------------------------

namespace MediaInfoLib
{

//***************************************************************************
// Constructor/Destructor
//***************************************************************************

//---------------------------------------------------------------------------
File__Disc::File__Disc()
:File__Analyze()
{
}

//---------------------------------------------------------------------------
File__Disc::~File__Disc() //Here because MediaInfo_Internal is not defined in the header file
{
}

//***************************************************************************
// Interface with the provider of the files
//***************************************************************************

//---------------------------------------------------------------------------
MediaInfo_Internal* File__Disc::Disc_File_Begin(const std::string& Name)
{
    auto& MI=Disc_Files[Name];
    MI.reset(new MediaInfo_Internal);
    MI->Option("File_IsReferenced", "1");
    MI->Option("File_DisplayCaptions", Config->Option("File_DisplayCaptions_Get"));
    if (IsSub || !Config->File_IsSeekable_Get())
    {
        MI->Config.File_IsSeekable_Set(false);
        MI->Config.File_IsForwardOnly=true; //The provider of the files skips the data
    }
    return MI.get();
}

//***************************************************************************
// Helpers
//***************************************************************************

//---------------------------------------------------------------------------
void File__Disc::Disc_Request(const std::string& Name, bool IsStream)
{
    Disc_Requests.push_back({Name, IsStream});
}

} //NameSpace

#endif
