/*@@@
File:           fgdc.hxx
Description:    FGDC geospatial metadata
@@@*/

#ifndef FGDC_HXX
#define FGDC_HXX

#include "schemadoc.hxx"

class FGDC : public SCHEMADOC {
public:
  explicit FGDC(PIDBOBJ DbParent);
  void AddFieldDefs() override;
  void ParseRecords(const RECORD& FileRecord) override;
  void ParseFields(PRECORD NewRecord) override;
  void ReplaceWithSpace(PCHR Data, INT Length) override;
  void FindEscapes(const CHR* Text, INT Length,
                   std::vector<TEXTESCAPE>* Escapes) override;
  DOUBLE ParseNumeric(const CHR* Buffer) override;
  INT ParseGPoly(const CHR* Buffer, DOUBLE Vertices[]) override;
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
               PSTRING StringBuffer) override;
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
               const STRING& RecordSyntax, PSTRING StringBuffer) override;

protected:
  std::string MapField(const std::vector<NAME>& Path, bool Attribute,
                       bool FullPath) const override;
  std::string GetTitle(const RESULT& ResultRecord) override;

private:
  bool NumericTypesReady = false;
  std::set<std::string> NumericDefined;
};

typedef FGDC* PFGDC;

#endif
