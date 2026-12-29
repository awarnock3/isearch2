#ifndef XMLNORM_HXX
#define XMLNORM_HXX

#include <string>
#include <vector>

#include "zipdoc.hxx"

class XMLNORM : public TEXTDOC {
public:
  struct NAME {
    std::string Uri;
    std::string Local;
  };

  XMLNORM(PIDBOBJ DbParent);
  void ParseRecords(const RECORD& FileRecord) override;
  void ParseFields(PRECORD NewRecord) override;
  void ReplaceWithSpace(PCHR Data, INT Length) override;
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
               PSTRING StringBuffer) override;
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
               const STRING& RecordSyntax, PSTRING StringBuffer) override;

protected:
  // Path starts at the root and contains namespace URIs and local names.
  // An attribute, if present, is last. Return an empty string to omit a field;
  // FullPath selects the path-qualified rather than the short field name.
  virtual std::string MapField(const std::vector<NAME>& Path,
                               bool Attribute, bool FullPath) const;
};

typedef XMLNORM* PXMLNORM;

#endif
