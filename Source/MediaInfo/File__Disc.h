/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Base of the parsers of the content of a disc (DVD Video, Blu-ray...)
//
// The parser of the file system of a disc image (see File_Iso9660) or the
// reader of a directory (see Reader_Directory) gives the files, the parser of
// the content says which files it needs and merges them
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#ifndef MediaInfo_File__DiscH
#define MediaInfo_File__DiscH
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "MediaInfo/File__Analyze.h"
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
//---------------------------------------------------------------------------

namespace MediaInfoLib
{

class MediaInfo_Internal;

//***************************************************************************
// Class File__Disc
//***************************************************************************

class File__Disc : public File__Analyze
{
public :
    //Constructor/Destructor
    File__Disc();
    ~File__Disc();

    //In, names are complete and with "/" on every platform (e.g. "BDMV/STREAM/00001.m2ts"), the ones of the directories end with "/"
    std::set<std::string> Disc_Names;

    //Out
    struct disc_request
    {
        std::string         Name;
        bool                IsStream; //Audio and video data
    };
    std::vector<disc_request> Disc_Requests; //Files to parse, removed by the provider of the files when it takes them in account
    bool Disc_IsUdf=false; //The file system of this content is UDF, ISO 9660 may be incomplete when both are present (e.g. cut file names and sizes)

    //Interface with the provider of the files, by order of call
    virtual bool Disc_IsNeeded(const std::string& Name)=0; //The names of the files of this directory are needed, or this file may be requested
    virtual bool Disc_Begin()=0; //All names are known, returns false if this is not the right parser for them
    virtual MediaInfo_Internal* Disc_File_Begin(const std::string& Name); //Beginning of the parsing of a requested file, returns its parser
    virtual void Disc_File_End(const std::string&) {} //End of the parsing of this file
    virtual void Disc_Continue() {} //End of the parsing of all the requested files, this is the end if there is no new request
    virtual void Disc_Finish()=0; //Fills the streams with the parsed files, maybe without some of the requested files

protected :
    //Helpers
    void Disc_Request(const std::string& Name, bool IsStream=false);

    //Temp
    std::map<std::string, std::unique_ptr<MediaInfo_Internal> > Disc_Files; //Parsed files, the key is the name
};

} //NameSpace

#endif
