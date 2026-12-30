/*@@@
File:		iso19115.cxx
Description:	Class ISO19115 - metadata about geographic data
@@@*/

#include <ctype.h>

#include "isearch.hxx"
#include "date.hxx"
#include "fieldvalue.hxx"
#include "iso19115.hxx"

// Made with doctype/xsd2table.py -v from https://data.noaa.gov/resources/iso19139
// (schema.xsd and what it includes: gmi, gmd, gco, gmx, gss, gts, gsr, srv, and
// GML 3.2).
static const SCHEMADOC::SCHEMA Schema = {
  // GROUP
  "AbstractCRS AbstractCT_Catalogue AbstractContinuousCoverage "
  "AbstractCoordinateOperation AbstractCoordinateSystem AbstractCoverage "
  "AbstractCurve AbstractDQ_Completeness AbstractDQ_Element "
  "AbstractDQ_LogicalConsistency AbstractDQ_PositionalAccuracy "
  "AbstractDQ_Result AbstractDQ_TemporalAccuracy AbstractDQ_ThematicAccuracy "
  "AbstractDS_Aggregate AbstractDatum AbstractDiscreteCoverage "
  "AbstractEX_GeographicExtent AbstractFeature AbstractFeatureCollection "
  "AbstractGML AbstractGeneralConversion AbstractGeneralDerivedCRS "
  "AbstractGeneralOperationParameter AbstractGeneralParameterValue "
  "AbstractGeneralTransformation AbstractGeometricAggregate "
  "AbstractGeometricPrimitive AbstractGeometry AbstractGriddedSurface "
  "AbstractImplicitGeometry AbstractMD_ContentInformation "
  "AbstractMD_Identification AbstractMD_SpatialRepresentation "
  "AbstractMI_GeolocationInformation AbstractMX_File AbstractOperation "
  "AbstractParametricCurveSurface AbstractRS_ReferenceSystem AbstractRing "
  "AbstractSV_AbstractServiceSpecification AbstractSingleCRS "
  "AbstractSingleOperation AbstractSolid AbstractSurface AbstractTimeComplex "
  "AbstractTimeGeometricPrimitive AbstractTimeObject AbstractTimePrimitive "
  "AbstractTimeSlice AbstractTimeTopologyPrimitive AbstractTopoPrimitive "
  "AbstractTopology AffineCS AffinePlacement Arc ArcByBulge ArcByCenterPoint "
  "ArcString ArcStringByBulge Array BSpline Bag BaseUnit Bezier CI_Address "
  "CI_Citation CI_Contact CI_Date CI_OnlineResource CI_ResponsibleParty "
  "CI_Series CI_Telephone CT_CodelistCatalogue CT_CrsCatalogue "
  "CT_UomCatalogue CartesianCS Circle CircleByCenterPoint "
  "ClAlternativeExpression Clothoid CodeAlternativeExpression CodeDefinition "
  "CodeListDictionary CompositeCurve CompositeSolid CompositeSurface "
  "CompositeValue CompoundCRS ConcatenatedOperation Cone ConventionalUnit "
  "Conversion CoordinateSystemAlt CoordinateSystemAxis "
  "CoordinateSystemAxisAlt CoverageMappingRule CrsAlt CubicSpline Curve "
  "Cylinder CylindricalCS DCP DQ_AbsoluteExternalPositionalAccuracy "
  "DQ_AccuracyOfATimeMeasurement DQ_CompletenessCommission "
  "DQ_CompletenessOmission DQ_ConceptualConsistency DQ_ConformanceResult "
  "DQ_DataQuality DQ_DomainConsistency DQ_FormatConsistency "
  "DQ_GriddedDataPositionalAccuracy DQ_NonQuantitativeAttributeAccuracy "
  "DQ_QuantitativeAttributeAccuracy DQ_QuantitativeResult "
  "DQ_RelativeInternalPositionalAccuracy DQ_Scope DQ_TemporalConsistency "
  "DQ_TemporalValidity DQ_ThematicClassificationCorrectness "
  "DQ_TopologicalConsistency DS_Association DS_DataSet DS_Initiative "
  "DS_OtherAggregate DS_Platform DS_ProductionSeries DS_Sensor DS_Series "
  "DS_StereoMate DataBlock DatumAlt Definition DefinitionCollection "
  "DefinitionProxy DerivedCRS DerivedUnit Dictionary DirectedObservation "
  "DirectedObservationAtDistance DirectionDescription DirectionVector "
  "DynamicFeature DynamicFeatureCollection EX_BoundingPolygon EX_Extent "
  "EX_GeographicBoundingBox EX_GeographicDescription EX_SpatialTemporalExtent "
  "EX_TemporalExtent EX_VerticalExtent Edge Ellipsoid EllipsoidAlt "
  "EllipsoidalCS EngineeringCRS EngineeringDatum Envelope "
  "EnvelopeWithTimePeriod Face FeatureCollection File GeocentricCRS Geodesic "
  "GeodesicString GeodeticCRS GeodeticDatum GeographicCRS GeometricComplex "
  "Grid GridCoverage GridEnvelope GridFunction ISBN ISSN ImageCRS ImageDatum "
  "Knot LE_Algorithm LE_NominalResolution LE_ProcessStep LE_ProcessStepReport "
  "LE_Processing LE_Source LI_Lineage LI_ProcessStep LI_Source LineString "
  "LineStringSegment LinearCS LinearRing MD_AggregateInformation "
  "MD_ApplicationSchemaInformation MD_Band MD_BrowseGraphic MD_Constraints "
  "MD_CoverageDescription MD_DataIdentification MD_DigitalTransferOptions "
  "MD_Dimension MD_Distribution MD_Distributor MD_ExtendedElementInformation "
  "MD_FeatureCatalogueDescription MD_Format MD_GeometricObjects "
  "MD_Georectified MD_Georeferenceable MD_GridSpatialRepresentation "
  "MD_Identifier MD_ImageDescription MD_Keywords MD_LegalConstraints "
  "MD_MaintenanceInformation MD_Medium MD_Metadata "
  "MD_MetadataExtensionInformation MD_PortrayalCatalogueReference "
  "MD_RangeDimension MD_ReferenceSystem MD_RepresentativeFraction "
  "MD_Resolution MD_ScopeDescription MD_SecurityConstraints "
  "MD_ServiceIdentification MD_StandardOrderProcess MD_Usage "
  "MD_VectorSpatialRepresentation MI_AcquisitionInformation MI_Band "
  "MI_CoverageDescription MI_Event MI_GCP MI_GCPCollection MI_Georectified "
  "MI_Georeferenceable MI_ImageDescription MI_Instrument MI_Metadata "
  "MI_Objective MI_Operation MI_Plan MI_Platform MI_PlatformPass "
  "MI_RangeElementDescription MI_RequestedDate MI_Requirement "
  "MI_SensorTypeCode ML_AffineCS ML_BaseUnit ML_CartesianCS ML_CodeDefinition "
  "ML_CodeListDictionary ML_CompoundCRS ML_ConcatenatedOperation "
  "ML_ConventionalUnit ML_Conversion ML_CoordinateSystemAxis ML_CylindricalCS "
  "ML_DerivedCRS ML_DerivedUnit ML_Ellipsoid ML_EllipsoidalCS "
  "ML_EngineeringCRS ML_EngineeringDatum ML_GeodeticCRS ML_GeodeticDatum "
  "ML_ImageCRS ML_ImageDatum ML_LinearCS ML_OperationMethod "
  "ML_OperationParameter ML_OperationParameterGroup ML_PassThroughOperation "
  "ML_PolarCS ML_PrimeMeridian ML_ProjectedCRS ML_SphericalCS ML_TemporalCRS "
  "ML_TemporalDatum ML_TimeCS ML_Transformation ML_UnitDefinition "
  "ML_UserDefinedCS ML_VerticalCRS ML_VerticalCS ML_VerticalDatum "
  "MX_Aggregate MX_DataFile MX_DataSet MX_SupportFile MemberName "
  "MovingObjectStatus MultiCurve MultiCurveCoverage MultiGeometry MultiPoint "
  "MultiPointCoverage MultiSolid MultiSolidCoverage MultiSurface "
  "MultiSurfaceCoverage Multiplicity MultiplicityRange Node "
  "ObliqueCartesianCS Observation OffsetCurve OperationAlt OperationMethod "
  "OperationMethodAlt OperationParameter OperationParameterAlt "
  "OperationParameterGroup OrientableCurve OrientableSurface PT_FreeText "
  "PT_Locale PT_LocaleContainer ParameterValue ParameterValueGroup "
  "PassThroughOperation Point PolarCS Polygon PolygonPatch PolyhedralSurface "
  "PrimeMeridian PrimeMeridianAlt ProjectedCRS QE_CoverageResult QE_Usability "
  "RS_Identifier Rectangle RectifiedGrid RectifiedGridCoverage Ring Row "
  "SV_CoupledResource SV_Interface SV_Operation SV_OperationChain "
  "SV_OperationChainMetadata SV_OperationMetadata SV_Parameter "
  "SV_PlatformNeutralServiceSpecification "
  "SV_PlatformSpecificServiceSpecification SV_Port SV_PortSpecification "
  "SV_Service SV_ServiceIdentification SV_ServiceSpecification "
  "SecondDefiningParameter Shell Solid Sphere SphericalCS Surface TemporalCRS "
  "TemporalCS TemporalDatum TimeCS TimeCalendar TimeCalendarEra TimeClock "
  "TimeCoordinateSystem TimeEdge TimeInstant TimeNode TimeOrdinalEra "
  "TimeOrdinalReferenceSystem TimePeriod TimeReferenceSystem "
  "TimeTopologyComplex Tin TopoComplex TopoCurve TopoPoint TopoSolid "
  "TopoSurface TopoVolume Transformation Triangle TriangulatedSurface "
  "TypeName UnitDefinition UomAlternativeExpression UserDefinedCS ValueArray "
  "VerticalCRS VerticalCS VerticalDatum aName abstract "
  "abstractAssociationRole abstractGeneralOperationParameterRef "
  "abstractInlineProperty abstractReference abstractStrictAssociationRole "
  "accessConstraints accessProperties acquisitionInformation acquisitionPlan "
  "acquisitionRequirement address administrativeArea affineCS "
  "aggregateCatalogue aggregateDataSetIdentifier aggregateDataSetName "
  "aggregateFile aggregationInfo algorithm alternateTitle "
  "alternativeExpression amendmentNumber applicationProfile "
  "applicationSchemaInfo associationType attributeDescription "
  "attributeInstances attributeType attributes authority axis "
  "axisDimensionProperties bandBoundaryDefinition baseCRS baseCurve "
  "baseGeodeticCRS baseGeographicCRS baseSurface bearing begin binding "
  "bitsPerValue boundedBy breakLines cameraCalibrationInformationAvailability "
  "cartesianCS cartesianCSRef cellGeometry centerLineOf centerOf centerPoint "
  "characterEncoding characterSet checkPoint checkPointAvailability "
  "checkPointDescription childOperation citation citedResponsibleParty city "
  "classification classificationSystem cloudCoverPercentage code codeEntry "
  "codeSpace codelistItem collectionIdentification collectionName "
  "collectiveTitle complex complianceCode component componentReferenceSystem "
  "composedOf compoundCRSRef compressionGenerationQuantity "
  "concatenatedOperationRef condition connectPoint constraintLanguage contact "
  "contactInfo contactInstructions container containsOperations contentInfo "
  "contentType context controlPoint controlPointAvailability conversion "
  "conversionRef conversionToPreferredUnit coordOperation "
  "coordinateOperationAccuracy coordinateOperationRef "
  "coordinateReferenceSystem coordinateSystem coordinateSystemAxisRef "
  "coordinateSystemRef cornerPoints country coupledResource couplingType "
  "coverageFunction credit crs crsRef curveArrayProperty curveMember "
  "curveMembers curveProperty cylindricalCS cylindricalCSRef dataFile "
  "dataQualityInfo dataSetURI dataSourceReference dataType dataset "
  "datasetCatalogue date dateBasis dateOfNextUpdate dateStamp dateTime "
  "dateType datum datumRef definedByConversion definition definitionMember "
  "definitionRef deliveryPoint denominator density densityUnits dependsOn "
  "derivationUnitTerm derivedCRSRef describes descriptionReference "
  "descriptiveKeywords descriptor detectedPolarisation dictionaryEntry "
  "dimension dimensionName dimensionSize directedEdge directedFace "
  "directedNode directedTopoSolid direction distributionFormat "
  "distributionInfo distributionOrderProcess distributor distributorContact "
  "distributorFormat distributorTransferOptions dmsAngle dmsAngleValue "
  "documentation domainCode domainSet domainValue dynamicMembers "
  "eastBoundLongitude edgeOf edition editionDate electronicMailAddress "
  "element ellipsoid ellipsoidRef ellipsoidalCS ellipsoidalCSRef end "
  "engineeringCRSRef engineeringDatum engineeringDatumRef "
  "environmentDescription epochOfUse equivalentScale errorStatistic "
  "evaluationMethodDescription evaluationMethodType evaluationProcedure "
  "expectedObjective expiryDate explanation extendedElementInformation "
  "extensionOnLineResource extent extentOf extentTypeCode exterior facsimile "
  "featureAttribute featureCatalogueCitation featureInstances featureMember "
  "featureMembers featureProperty featureType featureTypes features fees "
  "fieldOfApplication fileDecompressionTechnique fileDescription fileFormat "
  "fileIdentifier fileType filmDistortionInformationAvailability "
  "formatDistributor formulaCitation function gcp generalConversionRef "
  "generalOperationParameter generalTransformationRef geocentricCRSRef "
  "geodeticDatum geodeticDatumRef geographicCRSRef geographicCoordinates "
  "geographicElement geographicIdentifier geolocationInformation "
  "geometricObjectCount geometricObjectType geometricObjects geometryMember "
  "geometryMembers georeferencedParameters graphicOverview graphicsFile "
  "gridDomain groundResolution group handlingDescription has hierarchyLevel "
  "hierarchyLevelName history hoursOfService identificationInfo "
  "illuminationAzimuthAngle illuminationElevationAngle imageCRSRef imageDatum "
  "imageDatumRef imageQualityCode imagingCondition implSpec implementation "
  "includedWithDataset includesParameter includesSingleCRS includesValue "
  "indirectEntry individualName initiativeType instrument interior "
  "invocationName isolated issueIdentification keywords knot language "
  "languageCode latestAcceptableDate lensDistortionInformationAvailability "
  "level levelDescription levelOfDetail limits lineage linearCS linearCSRef "
  "linkage locale localisedString locationReference lower "
  "maintenanceAndUpdateFrequency maintenanceNote maxValue maximalComplex "
  "maximumOccurrence meanValue measureDescription measureIdentification "
  "mediumFormat mediumNote member members metaDataProperty "
  "metadataConstraints metadataExtensionInfo metadataMaintenance "
  "metadataStandardName metadataStandardVersion method minValue mountedOn "
  "multiCenterLineOf multiCenterOf multiCoverage multiCurveDomain "
  "multiCurveProperty multiEdgeOf multiExtentOf multiGeometryProperty "
  "multiLocation multiPointDomain multiPointProperty multiPosition "
  "multiSolidDomain multiSolidProperty multiSurfaceDomain "
  "multiSurfaceProperty nameOfMeasure nextEdge nominalSpatialResolution "
  "northBoundLatitude numberOfDimensions numberOfValues objective "
  "objectiveOccurance obligation obliqueCartesianCSRef offLine offset "
  "offsetBase onLine onlineResource opModel operatesOn operation "
  "operationDescription operationMethod operationMethodRef operationName "
  "operationParameter operationParameterGroupRef operationParameterRef "
  "operationRef optionality orderingInstructions organisationName "
  "orientationParameterAvailability orientationParameterDescription other "
  "otherCitationDetails otherConstraints output page parameter "
  "parameterCitation parameterValue parameters parentEntity parentIdentifier "
  "parentOperation partOf pass passThroughOperationRef patches peakResponse "
  "phone plan plannedAvailableDateTime platform pointArrayProperty "
  "pointInPixel pointMember pointMembers pointOfContact pointProperty "
  "pointRep polarCS polarCSRef polygon polygonPatches "
  "portrayalCatalogueCitation portrayalCatalogueInfo position positionName "
  "postalCode presentationForm previousEdge primeMeridian primeMeridianRef "
  "primitive priority priorityLocation procedureDescription processStep "
  "processedLevel processingInformation processingLevelCode processor "
  "projectedCRSRef propertyType protocol purpose quantityTypeReference "
  "radiometricCalibrationDataAvailability range rangeElement "
  "rangeElementDescription rangeParameters rangeSet rationale recipient "
  "rectifiedGridDomain refLocation reference referenceFrame "
  "referenceSystemIdentifier referenceSystemInfo referenceSystemRef "
  "relatedEvent relatedPass relatedSensor relatedTime repeatability report "
  "requestedDate requestedDateOfCollection requestor resolution "
  "resourceConstraints resourceFormat resourceMaintenance "
  "resourceSpecificUsage responsibleParty restrictions result "
  "resultContentDescription resultFile resultFormat resultOf "
  "resultSpatialRepresentation role roughConversionToPreferredUnit rows rule "
  "ruleReference runTimeParameters satisfiedRequirement satisifiedPlan "
  "scaleDenominator scanningResolution schemaAscii schemaLanguage "
  "secondDefiningParameter segments sensingInstrument sequence "
  "sequenceIdentifier series seriesMetadata serviceType serviceTypeVersion "
  "shortName significantEvent singleCRSRef singleOperationRef "
  "softwareDevelopmentFile softwareDevelopmentFileFormat softwareReference "
  "solidArrayProperty solidMember solidMembers solidProperty source sourceCRS "
  "sourceCitation sourceExtent sourceReferenceSystem sourceStep "
  "southBoundLatitude spatialExtent spatialRepresentationInfo "
  "spatialRepresentationType spatialResolution specificUsage specification "
  "sphericalCS sphericalCSRef sponsor standardDeviation start statement "
  "statusReference stopLines subCatalogue subComplex subject subset "
  "superComplex superset supplementalInformation supportFile "
  "surfaceArrayProperty surfaceMember surfaceMembers surfaceProperty target "
  "targetCRS temporalCRSRef temporalCSRef temporalDatum temporalDatumRef "
  "temporalElement temporalResolution textGroup theSV_Interface theSV_Port "
  "theSV_PortSpecification thesaurusName time timeCS title toneGradation "
  "topicCategory topoComplexProperty topoCurveProperty topoPointProperty "
  "topoPrimitiveMember topoPrimitiveMembers topoSurfaceProperty "
  "topoVolumeProperty topologyLevel track transferFunctionType "
  "transferOptions transferSize transformationDimensionDescription "
  "transformationDimensionMapping transformationParameterAvailability "
  "transformationRef transmittedPolarisation trianglePatches "
  "triangulationIndicator trigger turnaround type typeName typeSpec "
  "unitOfMeasure units unitsOfDistribution unitsSystem uomItem updateScope "
  "updateScopeDescription upper usageDateTime useConstraints useLimitation "
  "userContactInfo userDefinedCS userDefinedCSRef "
  "userDefinedMaintenanceFrequency userDeterminedLimitations userNote "
  "usesAffineCS usesAxis usesCS usesCartesianCS usesEllipsoid "
  "usesEllipsoidalCS usesEngineeringDatum usesGeodeticDatum usesImageDatum "
  "usesMethod usesObliqueCartesianCS usesOperation usesParameter "
  "usesPrimeMeridian usesSingleOperation usesSphericalCS usesTemporalCS "
  "usesTemporalDatum usesTimeCS usesValue usesVerticalCS usesVerticalDatum "
  "using validTime valueComponent valueComponents valueOfParameter "
  "valueProperty valueType valueUnit valuesOfGroup version versionDate "
  "versionNumber verticalCRS verticalCRSRef verticalCS verticalCSRef "
  "verticalDatum verticalDatumRef verticalElement voice volumes "
  "westBoundLongitude",
  // TEXT
  "a acceleration anchorDefinition anchorPoint angle associationName "
  "axisAbbrev axisDirection axisLabels axisName b beginPosition booleanValue "
  "bulge c catalogSymbol compassPoint compression coordinates d dataSource "
  "decimalMinutes defaultCodeSpace degree degrees derivedCRSType description "
  "distance domainOfValidity doubleOrNilReasonTupleList duration elevation "
  "endAngle endParameter endPosition factor fileName fileReference "
  "fileStructure formula gmlProfileSchema greenwichLongitude high "
  "horizontalAngle identifier inDimension integerValue integerValueList "
  "interval inverseFlattening isSphere julianReference keyword location "
  "locationName low lowerCorner maxLength maximumOccurs maximumValue measure "
  "methodFormula mimeType minimumOccurs minimumValue minutes "
  "modifiedCoordinate multiplicity name normal offsetVector operationVersion "
  "origin originPosition outDimension pixelInCell pos posList quantityType "
  "radius rangeMeaning realizationEpoch refDirection referenceDate "
  "referenceEvent referenceTime remarks reversePropertyName ruleDefinition "
  "scaleFactor scope seconds semiMajorAxis semiMinorAxis sequenceRule "
  "sourceDimensions speed startAngle startParameter startPoint status "
  "stringValue targetDimensions targetElement timeInterval timePosition "
  "tupleList upperCorner utcReference value valueFile valueList vector "
  "vectorAtEnd vectorAtStart verticalAngle weight",
  // INLINE
  "",
  // VALUE
  "AbstractGenericName AbstractMetaData AbstractObject AbstractScalarValue "
  "AbstractScalarValueList AbstractValue Anchor Angle Binary Boolean "
  "BooleanList CI_DateTypeCode CI_OnLineFunctionCode CI_PresentationFormCode "
  "CI_RoleCode Category CategoryExtent CategoryList CharacterString "
  "CompassPoint Count CountExtent CountList Country DCPList "
  "DQ_EvaluationMethodTypeCode DS_AssociationTypeCode DS_InitiativeTypeCode "
  "Date DateTime Decimal DirectionKeyword DirectionString Distance FileName "
  "GenericMetaData Integer LanguageCode Length LocalName "
  "LocalisedCharacterString LocationKeyWord LocationString "
  "MD_CellGeometryCode MD_CharacterSetCode MD_ClassificationCode "
  "MD_CoverageContentTypeCode MD_DatatypeCode MD_DimensionNameTypeCode "
  "MD_DistributionUnits MD_GeometricObjectTypeCode MD_ImagingConditionCode "
  "MD_KeywordTypeCode MD_MaintenanceFrequencyCode MD_MediumFormatCode "
  "MD_MediumNameCode MD_ObligationCode MD_PixelOrientationCode "
  "MD_ProgressCode MD_RestrictionCode MD_ScopeCode "
  "MD_SpatialRepresentationTypeCode MD_TopicCategoryCode MD_TopologyLevelCode "
  "MI_BandDefinition MI_ContextCode MI_GeometryTypeCode MI_ObjectiveTypeCode "
  "MI_OperationTypeCode MI_PolarisationOrientationCode MI_PriorityCode "
  "MI_SequenceCode MI_TransferFunctionTypeCode MI_TriggerCode MX_ScopeCode "
  "MappingRule Measure MimeFileType Null Quantity QuantityExtent QuantityList "
  "Real Record RecordType SV_CouplingType SV_OperationModel "
  "SV_ParameterDirection SV_ServiceType Scale ScopedName TM_PeriodDuration "
  "URL UnlimitedInteger",
  // EMPTY
  "AbstractCurveSegment AbstractSurfacePatch",
  // Attributes
  "*@actuate *@aggregationType *@arcrole *@axisLabels *@codeSpace *@from "
  "*@href *@id *@label *@nilReason *@owns *@remoteSchema *@role *@show "
  "*@srsDimension *@srsName *@title *@to *@type *@uom *@uomLabels *@uuid "
  "*@uuidref AbstractCurveSegment@numDerivativeInterior "
  "AbstractCurveSegment@numDerivativesAtEnd "
  "AbstractCurveSegment@numDerivativesAtStart AbstractGriddedSurface@columns "
  "AbstractGriddedSurface@rows AbstractTimeGeometricPrimitive@frame "
  "Arc@numArc ArcByBulge@numArc ArcByCenterPoint@interpolation "
  "ArcByCenterPoint@numArc ArcByCenterPoint@numDerivativeInterior "
  "ArcByCenterPoint@numDerivativesAtEnd "
  "ArcByCenterPoint@numDerivativesAtStart ArcString@interpolation "
  "ArcString@numArc ArcString@numDerivativeInterior "
  "ArcString@numDerivativesAtEnd ArcString@numDerivativesAtStart "
  "ArcStringByBulge@interpolation ArcStringByBulge@numArc "
  "ArcStringByBulge@numDerivativeInterior "
  "ArcStringByBulge@numDerivativesAtEnd "
  "ArcStringByBulge@numDerivativesAtStart BSpline@interpolation "
  "BSpline@isPolynomial BSpline@knotType BSpline@numDerivativeInterior "
  "BSpline@numDerivativesAtEnd BSpline@numDerivativesAtStart "
  "Bezier@interpolation Bezier@isPolynomial Binary@src "
  "CI_DateTypeCode@codeList CI_DateTypeCode@codeListValue "
  "CI_OnLineFunctionCode@codeList CI_OnLineFunctionCode@codeListValue "
  "CI_PresentationFormCode@codeList CI_PresentationFormCode@codeListValue "
  "CI_RoleCode@codeList CI_RoleCode@codeListValue Circle@numArc "
  "Clothoid@interpolation Clothoid@numDerivativeInterior "
  "Clothoid@numDerivativesAtEnd Clothoid@numDerivativesAtStart Cone@columns "
  "Cone@horizontalCurveType Cone@rows Cone@verticalCurveType Country@codeList "
  "Country@codeListValue CubicSpline@degree CubicSpline@interpolation "
  "CubicSpline@numDerivativeInterior CubicSpline@numDerivativesAtEnd "
  "CubicSpline@numDerivativesAtStart Cylinder@columns "
  "Cylinder@horizontalCurveType Cylinder@rows Cylinder@verticalCurveType "
  "DCPList@codeList DCPList@codeListValue "
  "DQ_EvaluationMethodTypeCode@codeList "
  "DQ_EvaluationMethodTypeCode@codeListValue DS_AssociationTypeCode@codeList "
  "DS_AssociationTypeCode@codeListValue DS_InitiativeTypeCode@codeList "
  "DS_InitiativeTypeCode@codeListValue EnvelopeWithTimePeriod@frame "
  "Face@universal FileName@src Geodesic@interpolation "
  "Geodesic@numDerivativeInterior Geodesic@numDerivativesAtEnd "
  "Geodesic@numDerivativesAtStart GeodesicString@interpolation "
  "GeodesicString@numDerivativeInterior GeodesicString@numDerivativesAtEnd "
  "GeodesicString@numDerivativesAtStart Grid@dimension LanguageCode@codeList "
  "LanguageCode@codeListValue LineStringSegment@interpolation "
  "LineStringSegment@numDerivativeInterior "
  "LineStringSegment@numDerivativesAtEnd "
  "LineStringSegment@numDerivativesAtStart LocalisedCharacterString@locale "
  "MD_CellGeometryCode@codeList MD_CellGeometryCode@codeListValue "
  "MD_CharacterSetCode@codeList MD_CharacterSetCode@codeListValue "
  "MD_ClassificationCode@codeList MD_ClassificationCode@codeListValue "
  "MD_CoverageContentTypeCode@codeList "
  "MD_CoverageContentTypeCode@codeListValue MD_DatatypeCode@codeList "
  "MD_DatatypeCode@codeListValue MD_DimensionNameTypeCode@codeList "
  "MD_DimensionNameTypeCode@codeListValue MD_DistributionUnits@codeList "
  "MD_DistributionUnits@codeListValue MD_GeometricObjectTypeCode@codeList "
  "MD_GeometricObjectTypeCode@codeListValue MD_ImagingConditionCode@codeList "
  "MD_ImagingConditionCode@codeListValue MD_KeywordTypeCode@codeList "
  "MD_KeywordTypeCode@codeListValue MD_MaintenanceFrequencyCode@codeList "
  "MD_MaintenanceFrequencyCode@codeListValue MD_MediumFormatCode@codeList "
  "MD_MediumFormatCode@codeListValue MD_MediumNameCode@codeList "
  "MD_MediumNameCode@codeListValue MD_ProgressCode@codeList "
  "MD_ProgressCode@codeListValue MD_RestrictionCode@codeList "
  "MD_RestrictionCode@codeListValue MD_ScopeCode@codeList "
  "MD_ScopeCode@codeListValue MD_SpatialRepresentationTypeCode@codeList "
  "MD_SpatialRepresentationTypeCode@codeListValue "
  "MD_TopologyLevelCode@codeList MD_TopologyLevelCode@codeListValue "
  "MI_BandDefinition@codeList MI_BandDefinition@codeListValue "
  "MI_ContextCode@codeList MI_ContextCode@codeListValue "
  "MI_GeometryTypeCode@codeList MI_GeometryTypeCode@codeListValue "
  "MI_ObjectiveTypeCode@codeList MI_ObjectiveTypeCode@codeListValue "
  "MI_OperationTypeCode@codeList MI_OperationTypeCode@codeListValue "
  "MI_PolarisationOrientationCode@codeList "
  "MI_PolarisationOrientationCode@codeListValue MI_PriorityCode@codeList "
  "MI_PriorityCode@codeListValue MI_SequenceCode@codeList "
  "MI_SequenceCode@codeListValue MI_TransferFunctionTypeCode@codeList "
  "MI_TransferFunctionTypeCode@codeListValue MI_TriggerCode@codeList "
  "MI_TriggerCode@codeListValue MX_ScopeCode@codeList "
  "MX_ScopeCode@codeListValue OffsetCurve@numDerivativeInterior "
  "OffsetCurve@numDerivativesAtEnd OffsetCurve@numDerivativesAtStart "
  "OrientableCurve@orientation OrientableSurface@orientation "
  "PolygonPatch@interpolation Rectangle@interpolation RectifiedGrid@dimension "
  "SV_CouplingType@codeList SV_CouplingType@codeListValue "
  "SV_ServiceType@codeList SV_ServiceType@codeListValue Sphere@columns "
  "Sphere@horizontalCurveType Sphere@rows Sphere@verticalCurveType "
  "TimeInstant@frame TimePeriod@frame TopoComplex@isMaximal "
  "TopoSolid@universal Triangle@interpolation UnlimitedInteger@isInfinite "
  "beginPosition@calendarEraName beginPosition@frame "
  "beginPosition@indeterminatePosition coordinates@cs coordinates@decimal "
  "coordinates@ts degrees@direction derivationUnitTerm@exponent "
  "directedEdge@orientation directedFace@orientation directedNode@orientation "
  "directedTopoSolid@orientation endPosition@calendarEraName "
  "endPosition@frame endPosition@indeterminatePosition interval@factor "
  "interval@radix interval@unit metaDataProperty@about "
  "originPosition@calendarEraName originPosition@frame "
  "originPosition@indeterminatePosition posList@count "
  "priorityLocation@priority relatedTime@relativePosition "
  "sequenceRule@axisOrder sequenceRule@order timeInterval@factor "
  "timeInterval@radix timeInterval@unit timePosition@calendarEraName "
  "timePosition@frame timePosition@indeterminatePosition tupleList@cs "
  "tupleList@decimal tupleList@ts",
  // NUMBER
  "a acceleration angle b bitsPerValue bulge c cloudCoverPercentage "
  "collectionIdentification compressionGenerationQuantity d decimalMinutes "
  "degree denominator density dimensionSize distance domainCode "
  "eastBoundLongitude elevation endAngle endParameter factor "
  "geometricObjectCount greenwichLongitude groundResolution horizontalAngle "
  "illuminationAzimuthAngle illuminationElevationAngle inDimension "
  "integerValue interval inverseFlattening julianReference lower maxLength "
  "maxValue maximumOccurs maximumValue meanValue measure minValue "
  "minimumOccurs minimumValue minutes modifiedCoordinate multiplicity "
  "nominalSpatialResolution northBoundLatitude numberOfDimensions "
  "numberOfValues offset outDimension peakResponse radius resolution "
  "scaleFactor scanningResolution seconds semiMajorAxis semiMinorAxis "
  "sourceDimensions southBoundLatitude speed standardDeviation startAngle "
  "startParameter targetDimensions timeInterval toneGradation transferSize "
  "upper verticalAngle volumes weight westBoundLongitude",
  // DATE
  "beginPosition date dateOfNextUpdate dateStamp dateTime editionDate "
  "endPosition expiryDate latestAcceptableDate origin originPosition "
  "plannedAvailableDateTime realizationEpoch referenceDate "
  "requestedDateOfCollection time timePosition usageDateTime versionDate"
};


ISO19115::ISO19115(PIDBOBJ DbParent)
  : SCHEMADOC(DbParent, "ISO19115", Schema, { "MD_Metadata", "MI_Metadata" }) {
}


std::string
ISO19115::GetTitle(const RESULT& ResultRecord) {
  for (const char* Name : { "CITATION.TITLE", "TITLE", "FILEIDENTIFIER" }) {
    const std::vector<std::string> Values = GetValues(ResultRecord, Name);
    if (!Values.empty()) return Values.front();
  }
  return SCHEMADOC::GetTitle(ResultRecord);
}


std::string
ISO19115::QualifiedField(const std::vector<NAME>& Path) const {
  // The names of properties begin with a small letter.
  const std::string& Name = Path.back().Local;
  if (!islower((UCHR)Name[0])) return "";
  for (size_t x = Path.size() - 1; x > 0; x--)
    if (islower((UCHR)Path[x-1].Local[0]))
      return FieldName(Path[x-1].Local) + "." + FieldName(Name);
  return "";
}


std::string
ISO19115::GetFieldType(const std::string& Field) const {
  if (Field == "EX_GEOGRAPHICBOUNDINGBOX") return "GPOLY";
  if (Field == "TIMEPERIOD" || Field == "TIMEINSTANT") return "DATE-RANGE";
  return SCHEMADOC::GetFieldType(Field);
}


bool
ISO19115::ReadValue(const std::string& Type, const std::string& Xml,
		    DOUBLE* Numbers) const {
  if (Type == "GPOLY") {
    // In the order of FIELDVALUE.
    static const char* const Edges[] = {
      "westBoundLongitude", "northBoundLatitude", "eastBoundLongitude",
      "southBoundLatitude"
    };
    std::string Text;
    for (INT x = 0; x < 4; x++)
      if (!FindElement(Xml, Edges[x], &Text, nullptr) ||
	  !SCHEMADOC::ReadValue("NUM", Text, Numbers + x) ||
	  Numbers[x] < (x % 2 ? -90 : -360) || Numbers[x] > (x % 2 ? 90 : 360))
	return false;
    return Numbers[3] <= Numbers[1];
  }
  if (Type != "DATE-RANGE") return SCHEMADOC::ReadValue(Type, Xml, Numbers);

  DOUBLE Date[2];
  std::string Text;
  if (FindElement(Xml, "timePosition", &Text, nullptr) &&
      Xml.find("beginPosition") == std::string::npos &&
      SCHEMADOC::ReadValue("DATE", Text, Numbers))
    return true;
  // An end without a date is "now" or not known.
  Numbers[0] = 0;
  Numbers[1] = DATE_PRESENT;
  bool Found = false;
  static const char* const Names[] = {
    "beginPosition", "begin", "endPosition", "end"
  };
  for (INT x = 0; x < 4; x++)
    if (FindElement(Xml, Names[x], &Text, nullptr) &&
	SCHEMADOC::ReadValue("DATE", Text, Date)) {
      Numbers[x / 2] = Date[0];
      Found = true;
    }
  return Found && FIELDVALUE::Day(Numbers[0], false) <=
    FIELDVALUE::Day(Numbers[1], true);
}


bool
ISO19115::LeavesOut(const NAME& Attribute) const {
  return Attribute.Local == "codeList" || SCHEMADOC::LeavesOut(Attribute);
}
