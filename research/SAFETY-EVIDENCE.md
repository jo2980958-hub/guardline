# Guardline safety evidence (US + UK)

Fetched 2026-11-05 with curl. Quotes are verbatim from the fetched copies (kept
locally, not committed). Items not fetched are marked UNVERIFIED.

## Most usable facts

1. OSHA, 2024: 2,426 Severe Injury Reports involved an amputation, "27% of all SI Rs" (9,034 total). Manufacturing accounted for 1,348 of them. This covers federal-OSHA states only, about half of US workers. https://www.osha.gov/sites/default/files/2024_Annual_Report_of_Fed_OSHA_SIRs.pdf
2. BLS SOII 2023-2024 (two-year count): 4,100 private-industry days-away-from-work cases of "Amputations involving bone loss"; 1,820 of them in manufacturing (about 44%). https://www.bls.gov/iif/nonfatal-injuries-and-illnesses-tables/case-and-demographic-characteristics-table-r1-2023-2024.xlsx
3. BLS CFOI 2024: 213 US workers killed "Struck, caught, or compressed by running powered equipment" (226 in 2023), out of 5,070 fatal work injuries. https://www.bls.gov/news.release/cfoi.t02.htm
4. OSHA FY2026 (preliminary, Oct 2025 to Aug 2026): "Machine Guarding, general industry ( 29 CFR 1910.212 )" is 10th of the 10 most cited standards; lockout/tagout is 3rd. No counts are published on the page. https://www.osha.gov/top10citedstandards
5. OSHA's current amputations National Emphasis Program, CPL 03-00-027, took effect 6/27/2025 and targets 91 manufacturing NAICS codes using violations of 1910.147, .212, .213, .217 and .219. https://www.osha.gov/sites/default/files/enforcement/directives/CPL-03-00-027.pdf
6. 29 CFR 1910.217(c)(3)(iii)(c): a presence-sensing device failure must not prevent "the normal stopping action", must prevent "the initiation of a successive stroke until the failure is corrected", and "The failure shall be indicated by the system." Safety distance: "D s = 63 inches/second × T s". https://www.ecfr.gov/current/title-29/part-1910/section-1910.217
7. HSE, Great Britain 2025/26 (provisional): 10 of 126 worker deaths were "Contact with moving machinery". In 2024/25p it was 13 of 124, and 60 of 666 over the five years 2020/21-2024/25. https://www.hse.gov.uk/statistics/fatals-overview.htm and https://www.hse.gov.uk/statistics/assets/docs/ridkind.xlsx
8. RIDDOR 2024/25p: 2,088 employer-reported non-fatal injuries from contact with moving machinery, 1,107 of them in manufacturing (13% of all manufacturing reports). HSE estimates reporting at "around half". https://www.hse.gov.uk/statistics/assets/docs/ridkind.xlsx
9. HSE prosecutions under PUWER reg 11(1): Duni Poppies Ltd fined £80,000 on 3 Nov 2026 (hand drawn into print rollers, two full and two partial finger amputations, no interlocked guard). Dlinexsign Ltd fined £20,000 plus £15,000 compensation on 23 Oct 2026 (saw, partial finger amputation). https://press.hse.gov.uk/2026/11/05/napkins-manufacturer-fined-after-workers-hand-trapped-in-machinery/ and https://press.hse.gov.uk/2026/10/28/engineering-company-fined-after-worker-suffers-finger-amputation-2/
10. PUWER reg 11(1)(b) requires measures effective "to stop the movement of any dangerous part of machinery ... before any part of a person enters a danger zone". HSE L22 para 165 says operators should not be able to restart "simply by resetting a protection device such as ... a person's withdrawal from an area covered by a sensing device – operation of the start control should also be required." https://www.legislation.gov.uk/uksi/1998/2306/regulation/11 and https://www.hse.gov.uk/pubns/priced/l22.pdf
11. UK Supply of Machinery (Safety) Regulations 2008, Sch 2, 1.2.4.3: the e-stop command "must be sustained ... until that engagement is specifically overridden ... disengaging the device must not restart the machinery but only permit restarting". Under 1.2.1, for cable-less control, "an automatic stop must be activated when correct control signals are not received, including loss of communication." https://www.legislation.gov.uk/uksi/2008/1597/schedule/2
12. ISO 13849-1 Category 3 (via IFA Report 2/2017e, secondary): "a single fault in any of these parts does not lead to the loss of the safety function, and whenever reasonably practicable, the single fault is detected." ISO 13855 (older-edition wording, secondary): "S = (K x T ) + C ... K = 2 000 mm/s", with 1 600 mm/s where S > 500 mm. https://www.dguv.de/medien/ifa/en/pub/rep/pdf/reports-2019/report0217e/rep0217e.pdf and https://machinerysafety101.com/2015/05/29/presence-sensing-devices-reaching-sensing-fields/


---

## A. United States

### A1. OSHA Severe Injury Reports, 2024 annual report
URL: https://www.osha.gov/sites/default/files/2024_Annual_Report_of_Fed_OSHA_SIRs.pdf (linked from https://www.osha.gov/severeinjury), fetched 2026-11-05.
- "In 2024, a total of 9,034 Severe Injury Reports (SI Rs), or about 25 SI Rs per day, were submitted to OSHA from employers covered by federal OSHA."
- "2,426 ... 27% of all SI Rs submitted to OSHA in 2024 involved an amputation"
- Manufacturing (NAICS 31-33) row of the sector table: amputations "1,438" annual average 2015-2023, "1,348" in 2024. All-sector total: "2,598" (2015-2023 average), "2,426" (2024).
- Coverage caveat: the dataset covers "employers subject to federal enforcement authority, which OSHA estimates covers approximately half of U.S. workers." The severeinjury page adds that reports "do not include incidents in states covered by OSHA-approved State Plans."
- Reporting rule (severeinjury page): "OSHA requires employers to report all work-related severe injuries, defined as an amputation, in-patient hospitalization, or loss of an eye. The requirement began on January 1, 2015." Employers must report "within 24 hours"; fatalities "within 8 hours" (29 CFR 1904.39).
- Use: manufacturing accounts for 1,348 of 2,426 reported amputations in 2024 (about 56%, my arithmetic from the quoted table).

### A2. National Emphasis Program on Amputations: current CPL 03-00-027 (2025)
URL: https://www.osha.gov/sites/default/files/enforcement/directives/CPL-03-00-027.pdf (linked from https://www.osha.gov/machine-guarding), fetched 2026-11-05.
- "DIRECTIVE NUMBER: CPL 03-00-027 ... SIGNATURE DATE: 5/29/2025 EFFECTIVE DATE: 6/27/2025". "This Instruction supersedes CPL 03-00-022 ... December 10, 2019." "This instruction will terminate five years from the effective date."
- Background: "Injuries involving machinery or equipment often result in death or permanent disability. OSHA's enforcement history shows that employees performing servicing and maintenance on machinery or equipment are often injured when no machine guarding is present and/or energy control procedures are not implemented and followed."
- Targeting uses the same five standards: "29 CFR § 1910.147, 1910.212, 1910.213, 1910.217, and 1910.219". Category 2: manufacturing NAICS codes "where the BLS data showed 50 or more amputations per year for calendar years 2019-2022". Result: "Appendix B contains the resulting 91 six-digit NAICS codes".
- Confirms the BLS two-year aggregation used in A7: "Starting with reference period 2021-2022, data are aggregated for two-year periods (rather than one) for case circumstances and worker demographics for cases involving days away from work and days of job transfer or restriction."

### A2b. Previous NEP, CPL 03-00-022 (2019, superseded)
URL: https://www.osha.gov/sites/default/files/enforcement/directives/CPL_03-00-022.pdf (landing page https://www.osha.gov/enforcement/directives/cpl-03-00-022), fetched 2026-11-05.
- Status caveat: the landing page now says "Directives (Archived)" and "NOTICE: This is an OSHA Archive Document, and may no longer represent OSHA Policy." Information date "12/10/2019". Cite it as the 2019 NEP, not as current policy.
- Rationale (Executive Summary): "OSHA's enforcement history shows that employees are often injured when machinery or equipment is not properly guarded or maintained. This NEP targets industrial and manufacturing workplaces having machinery and equipment that can potentially cause amputations."
- Background: "Injuries involving machinery or equipment often result in death or permanent disability. OSHA's enforcement history shows that employees performing servicing and maintenance on machinery or equipment are often injured when no machine guarding is present."
- Appendix A: "OSHA selected five standards (29 CFR §§ 1910.147, 1910.212, 1910.213, 1910.217, and 1910.219) that are generally recognized as being related to amputation hazards."
- Appendix A, Category 2: NAICS codes with "BLS incidence rates of 7.5 or greater for amputations for any year. Seven and a half is 2.5 times the average overall rate, for manufacturing, an incidence rate of 3.0 averaged over the four years of data" (per 10,000 full-time workers, days-away-from-work cases, 2014-2017).
- Category 3 threshold: "BLS numbers of 50 or more amputations per year"; Category 4: employer-reported amputations "of 25 or more per year", "as the OIS data are federal plan only and therefore are representative of approximately half the BLS data."

### A3. OSHA top 10 most cited standards
URL: https://www.osha.gov/top10citedstandards, fetched 2026-11-05 (page stamped "[Updated: 10/5/26]").
- "Top 10 Most Frequently Cited Standards for Fiscal Year 2026 (Oct. 1, 2025, to Aug. 31, 2026)" ... "preliminary top 10 most frequently cited standards following inspections of worksites by federal OSHA for all industries."
- Machine guarding is 10th: "Machine Guarding, general industry ( 29 CFR 1910.212 )". Lockout/tagout is 3rd: "Control of Hazardous Energy (lockout/tagout), general industry ( 29 CFR 1910.147 )".
- The page gives the ranking only; it lists no citation counts. Counts per standard: UNVERIFIED.

### A4. OSHA 3170, "Safeguarding Equipment and Protecting Employees from Amputations"
URL: https://www.osha.gov/sites/default/files/publications/osha3170.pdf, fetched 2026-11-05. Booklet is "OSHA 3170-02R 2007"; its numbers are 2005 BLS data and are old. Use for definitions, not for current counts.
- "The U.S. Bureau of Labor Statistics 2005 annual survey data indicated that there were 8,450 non-fatal amputation cases – involving days away from work – for all private industry. Approximately forty-four percent (44%) of all workplace amputations occurred in the manufacturing sector"
- "The most prevalent injury source was, by far, machinery, which accounted for approximately 60% (5,080 instances) of the amputation cases."
- "Safeguarding devices either prevent or detect operator contact with the point of operation or stop potentially hazardous machine motion if any part of an individual's body is within the hazardous portion of the machine."
- Quoting ANSI B11.19-2003: "Safeguarding device: A device that detects or prevents inadvertent access to a hazard."
- "Machine safeguarding must be supplemented by an effective energy control (lockout/tagout)" program.
- Press clutches: "part-revolution mechanical power presses can be equipped with presence-sensing devices, but full-revolution mechanical power presses cannot." Relevance: a camera stop only protects where the machine can actually be stopped mid-cycle.

### A5. 29 CFR 1910.212, general requirements for all machines
URL: https://www.ecfr.gov/api/versioner/v1/full/2025-01-01/title-29.xml?part=1910&section=1910.212 (eCFR, text as of 2025-01-01), fetched 2026-11-05. Human page: https://www.ecfr.gov/current/title-29/part-1910/section-1910.212
- (a)(1): "One or more methods of machine guarding shall be provided to protect the operator and other employees in the machine area from hazards such as those created by point of operation, ingoing nip points, rotating parts, flying chips and sparks. Examples of guarding methods are—barrier guards, two-hand tripping devices, electronic safety devices, etc."
- (a)(3)(i): "Point of operation is the area on a machine where work is actually performed upon the material being processed."
- (a)(3)(ii): "The point of operation of machines whose operation exposes an employee to injury, shall be guarded. The guarding device shall be in conformity with any appropriate standards therefor, or, in the absence of applicable specific standards, shall be so designed and constructed as to prevent the operator from having any part of his body in the danger zone during the operating cycle."
- (a)(3)(iii): hand tools "shall not be in lieu of other guarding required by this section, but can only be used to supplement protection provided."
- Note for the pitch: "electronic safety devices" are named as a guarding method, and the test is that no body part is "in the danger zone during the operating cycle". A camera that stops the machine fits the device category; whether it meets the test depends on stopping time and distance (see A6, C6).

### A6. 29 CFR 1910.217, mechanical power presses (presence-sensing devices)
URL: https://www.ecfr.gov/api/versioner/v1/full/2025-01-01/title-29.xml?part=1910&section=1910.217, fetched 2026-11-05.
- (c)(3)(iii): "A presence sensing point of operation device shall protect the operator ... and shall be interlocked into the control circuit to prevent or stop slide motion if the operator's hand or other part of his body is within the sensing field of the device during the downstroke of the press slide."
- (c)(3)(iii)(a): "The device may not be used on machines using full revolution clutches."
- (c)(3)(iii)(c): "The device shall be constructed so that a failure within the system does not prevent the normal stopping action from being applied to the press when required, but does prevent the initiation of a successive stroke until the failure is corrected. The failure shall be indicated by the system." (This is the US regulatory basis for our latched fault + indicated fault + no restart.)
- (c)(3)(iii)(d): "Muting (bypassing of the protective function) of such device, during the upstroke of the press slide, is permitted for the purpose of parts ejection, circuit checking, and feeding."
- (c)(3)(iii)(e): "D s = 63 inches/second × T s where: D s = minimum safety distance (inches); 63 inches/second = hand speed constant; and T s = stopping time of the press measured at approximately 90° position of crankshaft rotation (seconds)."
- (h), presence-sensing device initiation (PSDI), fuller formula: "Ds = Hs × (Ts + Tp + Tr + 2Tm) + Dp" with "Hs = Hand speed constant of 63 inches per second (1.6 m/s)", "Tp = Longest presence sensing device response time", "Tr = Longest response time, in seconds, of all interposing control elements between the presence sensing device and the clutch/brake". For us: camera frame latency + inference + QNX driver + relay drop-out all sit inside Tp + Tr.
- Worked example (my arithmetic, not from the source): a 100 ms total stop time gives Ds = 63 × 0.1 = 6.3 inches.

### A7. BLS nonfatal amputations, days-away-from-work cases (SOII, Table R1, 2023-2024)
URL: https://www.bls.gov/iif/nonfatal-injuries-and-illnesses-tables/case-and-demographic-characteristics-table-r1-2023-2024.xlsx (linked from https://www.bls.gov/iif/nonfatal-injuries-and-illnesses-tables.htm), fetched 2026-11-05. bls.gov returns "Access Denied" to bare curl; it worked with browser-style headers.
- Title: "TABLE R1. Number of nonfatal occupational injuries and illnesses involving days away from work, restricted activity, or job transfer (DART), days away from work (DAFW) ... by industry and selected natures of injury or illness, private industry, 2023-2024".
- Column "Amputations involving bone loss": All industry, DAFW = 4,100; DART = 4,390. Manufacturing (31-33), DAFW = 1,820; DART = 1,960.
- Period caveat: these are two-year counts. CPL 03-00-027 (A2) states BLS case-circumstance data "are aggregated for two-year periods (rather than one)" from 2021-2022 on. So 4,100 DAFW amputations over 2023-2024, about 2,050 a year (the per-year split is my arithmetic).
- Manufacturing share of DAFW amputations: 1,820 / 4,100, about 44% (my arithmetic). OSHA 3170 gave the same 44% share for 2005.
- Older single-year figure, from the 2015 BLS release https://www.bls.gov/news.release/osh2.nr0.htm (fetched 2026-11-05): "Fractures (31 days), carpal tunnel syndrome (28 days), and amputations (22 days) required 14 or more additional median days away from work to recuperate than all types (8 days) of injuries or illnesses in 2015."

### A8. BLS Census of Fatal Occupational Injuries 2024
URLs: https://www.bls.gov/news.release/cfoi.nr0.htm and Table 2 https://www.bls.gov/news.release/cfoi.t02.htm (both "Last Modified Date: February 19, 2026"), fetched 2026-11-05.
- "There were 5,070 fatal work injuries recorded in the United States in 2024, down 4.0 percent from 5,283 in 2023"
- "A worker died every 104 minutes from a work-related injury in 2024"
- Table 2, 2023 | 2024: "Struck, caught, or compressed by running powered equipment | 226 | 213". Parent row "Contact incidents | 779 | 756".
- Use: 213 US workers died in 2024 struck, caught or compressed by running powered equipment, the event type a machine stop is meant to prevent. This category is wider than machine guarding alone (it includes any running powered equipment).

---

## B. United Kingdom (Great Britain; HSE covers England, Scotland, Wales)

### B1. HSE fatal injuries, latest year 2025/26 (provisional)
URL: https://www.hse.gov.uk/statistics/fatals-overview.htm (page "Updated 2026-06-30"), fetched 2026-11-05. (https://www.hse.gov.uk/statistics/fatals.htm is now only a link hub.)
- "126 workers killed in work-related accidents in 2025/26 (RIDDOR)"
- Kind-of-accident table "for accident kinds accounting for 10 or more deaths": "Falls from a height 31 Struck by moving vehicle 24 Struck by moving object 21 Trapped by something collapsing/ overturning 18 Contact with moving machinery 10"
- Manufacturing deaths 2025/26: "Manufacturing 18".
- "Figures for 2025/26 are published as provisional at this stage and will be finalised July 2027."
- Full report https://www.hse.gov.uk/statistics/assets/docs/fatalinjuries.pdf ("Work-related fatal injuries in Great Britain, 2026 ... 1 July 2026"): about 60% of all fatal injuries "were accounted for by just three accident kinds: falls from a height, struck by a moving object and struck by a moving vehicle." Its machinery figures are in a chart and not extractable as text.

### B2. HSE RIDKIND tables: contact with moving machinery, fatal and non-fatal, 2014/15 to 2024/25
URL: https://www.hse.gov.uk/statistics/assets/docs/ridkind.xlsx (linked from the fatal injuries report), fetched 2026-11-05. Columns are quoted as headed in the sheet.
Table 1, "Work-related fatal injuries to workers (employees and the self-employed) in Great Britain by kind of accident": "Contact with moving machinery", all industries:

| Year | Machinery deaths | All deaths | Manufacturing machinery deaths |
|---|---|---|---|
| 2020/21 | 15 | 145 | 2 |
| 2021/22 | 15 | 123 | 5 |
| 2022/23 | 9 | 136 | 1 |
| 2023/24r | 8 | 138 | 2 |
| 2024/25p | 13 | 124 | 4 |

- Five years 2020/21-2024/25: 60 machinery deaths out of 666 (my sum; 666 is confirmed by the Kinds of Accident report, "a total of 666 fatal injuries over this period"). That is about 9%. In 2024/25p: 13 of 124, about 10%.

Table 2, "Work-related non-fatal injuries to employees ... by kind of accident" (RIDDOR, employer-reported), "Contact with moving machinery":
- 2024/25p, all industries: total 2,088 (specified 582, over-7-day 1,506) out of 59,219 all kinds; share column "0.04" (4%).
- 2024/25p, manufacturing: 1,107 out of 8,853; share "0.13" (13%). So about half of the GB machinery injuries reported in 2024/25 were in manufacturing (1,107 / 2,088, my arithmetic).
- 2023/24r: all industries 2,218; manufacturing 1,167.
- Under-reporting caveat, from the Kinds of Accident report (https://www.hse.gov.uk/statistics/assets/docs/kinds-of-accident.pdf, "Published 20 November 2025"): "it is known that RIDDOR defined non-fatal injuries to employees are substantially under reported by employers, with current levels of reporting estimated at around half".

### B3. PUWER 1998 (SI 1998/2306), regulations 11, 15, 16
URLs: https://www.legislation.gov.uk/uksi/1998/2306/regulation/11, /regulation/15, /regulation/16 (latest revised text), fetched 2026-11-05. Extent "E+W+S" (Northern Ireland has its own PUWER).
- Reg 11(1): "Every employer shall ensure that measures are taken in accordance with paragraph (2) which are effective— (a) to prevent access to any dangerous part of machinery or to any rotating stock-bar; or (b) to stop the movement of any dangerous part of machinery or rotating stock-bar before any part of a person enters a danger zone."
- Reg 11(2), the hierarchy: "(a) the provision of fixed guards enclosing every dangerous part ... where and to the extent that it is practicable to do so, but where or to the extent that it is not, then (b) the provision of other guards or protection devices where and to the extent that it is practicable to do so, but where or to the extent that it is not, then (c) the provision of jigs, holders, push-sticks or similar protection appliances". A camera stop is a "protection device" under (b): it is the next step only where fixed guards are not practicable.
- Reg 11(3), protection devices must: "(e) not be easily bypassed or disabled; (f) be situated at sufficient distance from the danger zone"; "(c) be maintained in an efficient state, in efficient working order and in good repair".
- Reg 11(5): "'danger zone' means any zone in or around machinery in which a person is exposed to a risk to health or safety from contact with a dangerous part of machinery".
- Reg 15 Stop controls: "(1) ... one or more readily accessible controls the operation of which will bring the work equipment to a safe condition in a safe manner. (2) ... shall bring the work equipment to a complete stop where necessary for reasons of health and safety. ... (4) Any control required by paragraph (1) shall operate in priority to any control which starts or changes the operating conditions of the work equipment."
- Reg 16 Emergency stop controls: "(1) Every employer shall ensure that, where appropriate, work equipment is provided with one or more readily accessible emergency stop controls unless it is not necessary by reason of the nature of the hazards and the time taken for the work equipment to come to a complete stop ... (2) Any control required by paragraph (1) shall operate in priority to any control required by regulation 15(1)."
- Mapping: reg 11(1)(b) "stop the movement ... before any part of a person enters a danger zone" is what the camera stop does; reg 15(4) and 16(2) give stop priority over start, and e-stop priority over normal stop. That is the precedence order in our QNX driver.

### B4. HSE prosecutions under PUWER reg 11(1), autumn 2026
(1) URL: https://press.hse.gov.uk/2026/11/05/napkins-manufacturer-fined-after-workers-hand-trapped-in-machinery/ (dated "5th November 2026"), fetched 2026-11-05.
- "her right hand was drawn into the machine and was trapped for several minutes." Injuries: "full amputations to her little finger and ring finger and partial amputations to her index and middle finger."
- "the machine did not have an interlocked guard to prevent access to the print rollers ... the company had previously been served with enforcement for other machinery guarding issues during site inspections in 2021, 2019, 2014, and 2010."
- "Duni Poppies Limited ... pleaded guilty to breaching The Provision and Use of Work Equipment Regulations 1998, Regulation 11(1). The company was fined £80,000 and order to pay £4,756 in costs at Warrington Magistrates Court on 3 November 2026."
- Context: the injury happened while she "was cleaning the rollers", that is, during a task done near the running machine.

(2) URL: https://press.hse.gov.uk/2026/10/28/engineering-company-fined-after-worker-suffers-finger-amputation-2/ (dated "28th October 2026"), fetched 2026-11-05.
- "Worker suffered a partial finger amputation when he reached into an inadequately guarded saw."
- "Having reached into the machine to retrieve a cut piece of material, his hand came into contact with the moving saw blade".
- "Dlinexsign Ltd ... pleaded guilty to breaching Regulation 11(1) ... The company was fined £20,000 and ordered to pay £15,000 in compensation ... and £9,064.34 in prosecution costs at Milton Keynes Magistrates' Court on 23 October 2026."
- HSE's stated expectation: "This will normally be achieved using fixed guarding, but where access is required, other protective measures such as interlocked guards may be necessary to ensure dangerous movement has stopped before a person can reach the danger zone."

Pitch caution: in both cases HSE named fixed or interlocked guards as the expected control. A camera stop should be pitched as an added layer, or for openings where a fixed guard is not practicable (PUWER 11(2)(b)), not as a replacement for guards.

---

## C. Standards concepts

The ISO and IEC standards are paywalled; we have not read the full texts. Below: (i) official catalogue abstracts from iso.org and webstore.iec.ch, (ii) the German statutory accident insurers' institute IFA Report 2/2017e, a free 300+ page application guide to EN ISO 13849-1:2015 (a secondary source; it predates the 2023 edition), (iii) HSE and OSHA text where it covers the same ground.

### C1. ISO 13849-1:2023: categories, PL, MTTFd, DC, CCF
Catalogue: https://www.iso.org/standard/73481.html, fetched 2026-11-05. "Publication date : 2023-04 ... Edition : 4 ... Previously Withdrawn ISO 13849-1:2015". Abstract: "This document specifies a methodology and provides related requirements, recommendations and guidance for the design and integration of safety‐related parts of control systems (SRP/CS) that perform safety functions, including the design of software." Also: "This document does not specify the safety functions or required performance levels (PL r ) that are to be used in particular applications" and "does not provide specific measures for security aspects".

Secondary, IFA Report 2/2017e: https://www.dguv.de/medien/ifa/en/pub/rep/pdf/reports-2019/report0217e/rep0217e.pdf (landing page https://www.dguv.de/ifa/publikationen/reports-download/reports-2017/ifa-report-2-2017/index-2.jsp), fetched 2026-11-05. It covers "the standard in its third, revised 2015 edition". The landing page notes "A revised 2025 edition is already available in German."
- Table 6.1, PL vs PFHD (per hour): "a ≥ 10-5 to < 10-4; b ≥ 3 ⋅ 10-6 to < 10-5; c ≥ 10-6 to < 3 ⋅ 10-6; d ≥ 10-7 to < 10-6; e ≥ 10-8 to < 10-7".
- Table 6.2, categories (system behaviour column):
  - B: "The occurrence of a fault can lead to the loss of the safety function."
  - 1: as B "but the probability of occurrence is lower than for Category B" ("Well-tried components and well-tried safety principles shall be used").
  - 2: "Safety function shall be checked at suitable intervals by the machine control system"; "The occurrence of a fault can lead to the loss of the safety function between the checks. The loss of the safety function is detected by the check."
  - 3: parts designed so that "a single fault in any of these parts does not lead to the loss of the safety function, and whenever reasonably practicable, the single fault is detected." Behaviour: "When a single fault occurs, the safety function is always performed. Some, but not all, faults will be detected. Accumulation of undetected faults can lead to the loss of the safety function."
  - 4: as 3, plus "a single fault is detected at or before the next demand upon the safety function, but that if this detection is not possible, an accumulation of undetected faults shall not lead to the loss of the safety function."
- MTTFD per channel: "Low 3 years ≤ MTTFD < 10 years; Medium 10 years ≤ MTTFD < 30 years; High 30 years ≤ MTTFD ≤ 100 years"; "Permissible only in Category 4: 100 years < MTTFD ≤ 2,500 years".
- DC: "None DC < 60%; Low 60% ≤ DC < 90%; Medium 90% ≤ DC < 99%; High 99% ≤ DC".
- CCF: "it must be demonstrated for Category 2, 3 and 4 systems that adequate measures have been taken against CCF. This is achieved by means of a points system for eight typical, for the most part technical counter-measures, with which at least 65 of a possible 100 points must be attained".
- Table 5.1 lists "Manual reset function" with the example "Acknowledgement when areas behind the protective device are vacated", and "Function for stopping in an emergency": "Response to actuation of an emergency-stop device with STO or SS1".
- Example 29, "Cascading of emergency stop devices by means of a safety module – Category 3 – PL e": "The signals from the emergency stop devices are read redundantly into the safety module K1 for fault detection ... The contactor relays K2 and K3 are also monitored in K1, by means of mechanically linked readback contacts." guardline follows the same input/output pattern (two antivalent e-stop channels in, two output relays, feedback readback), but it is NOT the same architecture: in the IFA example the two channels are evaluated by a redundant safety module, while guardline's decision logic is a single process on a single CPU, so its logic is single-channel.
- Restart interlock (muting example): "The installation can be restarted only by disabling of the restart interlock, i.e. by deliberate actuation and release of the start button S1." This supports reset-on-release (falling edge) rather than reset-on-press.
- Our claim discipline: Guardline is a prototype and is not certified to any PL or category. We can say the inputs and outputs follow the Category 3 pattern (two channels, cross-monitoring, fault latching) with single-channel logic; we cannot claim any category or PL.

### C2. IEC 62061 (SIL)
Catalogue: https://webstore.iec.ch/en/publication/59927 ("IEC 62061:2021+AMD1:2024"), fetched 2026-11-05: "IEC 62061:2021 specifies requirements and makes recommendations for the design, integration and validation of safety-related control systems (SCS) for machines ... This document is a machinery sector specific standard within the framework of IEC 61508 (all parts). The design of complex programmable electronic subsystems or subsystem elements is not within the scope of this document." It "does not cover ... other safety requirements necessary at the machine level such as safeguarding; – specific measures for security aspects – see IEC TR 63074."
- SIL levels and their PFH bands for IEC 62061: not in the abstract; UNVERIFIED from a primary source.

### C3. HSE L22, PUWER Approved Code of Practice and guidance (UK official guidance on reset, stops, protection devices)
URL: https://www.hse.gov.uk/pubns/priced/l22.pdf ("L22 (Fourth edition) ... Fourth edition 2014, amendments made 2018"), fetched 2026-11-05. Free PDF despite the "priced" path.
- Para 165, restart after a protective stop: "Restarting the equipment after any stoppage is subject to the same requirements. The stoppage may have been deliberate or may have happened, for example by the activation of a protection device. Operators should not normally be able to restart the equipment simply by resetting a protection device such as, for example, an interlock or a person's withdrawal from an area covered by a sensing device – operation of the start control should also be required." (Directly supports: person leaves zone does not restart; reset does not restart; a separate start is needed.)
- Appendix 1: "Protection devices do not prevent access to the danger zone but stop the movement of the dangerous part before contact is made. They will normally be used in conjunction with a guard. Typical examples are mechanical trip devices, active opto-electronic devices such as light curtains ... pressure-sensitive mats and two-hand controls."
- Para 145 hierarchy: "(a) fixed enclosing guards; (b) other guards or protection devices such as interlocked guards and pressure mats; (c) protection appliances such as jigs, holders and push-sticks etc."
- Para 174: "The stop control should take priority over any operating or start control."
- Para 175: "An emergency stop control should be provided where the other safeguards in place are not adequate to prevent risk when an irregular event occurs. However, an emergency stop control should not be considered as a substitute for safeguarding."
- Para 177: "Emergency stops are provided to enable a rapid response to potentially dangerous situations, they should not be used to stop the equipment during normal operation."
- Para 173: where power is kept on for production reasons, "control systems should be designed to immediately remove the power, should such an event occur."

### C4. Supply of Machinery (Safety) Regulations 2008, Schedule 2 (UK law; same text as EU Machinery Directive 2006/42/EC Annex I)
URL: https://www.legislation.gov.uk/uksi/2008/1597/schedule/2, fetched 2026-11-05. This is free primary law that states, in law, the behaviours ISO 13850 and ISO 13849 then detail.
- 1.2.1 Safety and reliability of control systems: "a fault in the hardware or the software of the control system does not lead to hazardous situations, errors in the control system logic do not lead to hazardous situations"; "the machinery must not start unexpectedly"; "the machinery must not be prevented from stopping if the stop command has already been given"; "the protective devices must remain fully effective or give a stop command". Also: "For cable-less control, an automatic stop must be activated when correct control signals are not received, including loss of communication." (Basis for our heartbeat-loss = stop.)
- 1.2.3 Starting: "It must be possible to start machinery only by voluntary actuation of a control device provided for the purpose. The same requirement applies: when restarting the machinery after a stoppage, whatever the cause".
- 1.2.4.1 Normal stop: "The machinery's stop control must have priority over the start controls."
- 1.2.4.3 Emergency stop: "Once active operation of the emergency stop device has ceased following a stop command, that command must be sustained by engagement of the emergency stop device until that engagement is specifically overridden; it must not be possible to engage the device without triggering a stop command; it must be possible to disengage the device only by an appropriate operation, and disengaging the device must not restart the machinery but only permit restarting. The emergency stop function must be available and operational at all times, regardless of the operating mode. Emergency stop devices must be a back-up to other safeguarding measures and not a substitute for them."
- 1.4.3 Special requirements for protective devices: "moving parts cannot start up while they are within the operator's reach, persons cannot reach moving parts while the parts are moving, and the absence or failure of one of their components prevents starting or stops the moving parts. Protective devices must be adjustable only by means of an intentional action."
- 1.7.1.2 Warning devices: "Where the health and safety of persons may be endangered by a fault in the operation of unsupervised machinery, the machinery must be equipped in such a way as to give an appropriate acoustic or light signal as a warning."

### C5. IEC 60204-1 stop categories 0/1/2, and the emergency stop rule
Catalogue: https://webstore.iec.ch/en/publication/26037 ("IEC 60204-1:2016+AMD1:2021"), fetched 2026-11-05: "applies to electrical, electronic and programmable electronic equipment and systems to machines not portable by hand while working". Sixth edition changes include "reorganization and revision to Clause 9, including requirements pertaining to safe torque off of PDS, emergency stop, and control circuit protection".
Secondary (consultant's article quoting the standard's definitions; labelled as secondary): Douglas Nix, "Emergency Stop Categories", https://machinerysafety101.com/2010/09/27/emergency-stop-categories/ ("Last updated on May 24th, 2026"), fetched 2026-11-05.
- IEC 60204-1 definitions as quoted there: Category 0, "stopping by immediate removal of power to the machine actuators (i.e. an uncontrolled stop"; Category 1, "a controlled stop ... with power available to the machine actuators to achieve the stop and then removal of power when the stop is achieved"; Category 2, "a controlled stop with power left available to the machine actuators."
- Emergency stop rule: "ISO 13850 limits the selection of stop category to Category 0 or 1 and excludes Category 2. This exclusion can be found in NFPA 79, IEC 60204-1, and CSA C22.2 No. 301 as well." And "ISO 13850, IEC 60204-1, and NFPA 79 explicitly limit emergency stop functions to Categories 0 and 1."
- Corroboration from IFA Report 2/2017e Table 5.2: "STO ... stop category 0 to EN 60204-1"; "SS1 ... STO following standstill ... stop category 1 to EN 60204-1"; "SS2 ... SOS following standstill ... stop category 2".
- For Guardline: de-energising the stop relay is a Category 0 stop (uncontrolled; power removed from actuators).

### C6. ISO 13855 safety distance S = (K × T) + C
Catalogue (current): https://www.iso.org/standard/80590.html, "ISO 13855:2024 - Safety of machinery — Positioning of safeguards with respect to the approach of the human body", fetched 2026-11-05. Scope covers "the position and dimension of the detection zone(s) of ESPE"; "Approaches such as running, jumping or falling, are not considered"; "applies to safeguards used on machinery for the protection of persons 14 years and older." The 2010 page https://www.iso.org/standard/42845.html says "Withdrawn ... New version available: ISO 13855:2024".
Secondary, quoting an older edition (ISO 13855 2005/2010 wording; the 2024 edition may differ, UNVERIFIED): https://machinerysafety101.com/2015/05/29/presence-sensing-devices-reaching-sensing-fields/, fetched 2026-11-05.
- "T = t 1 + t 2 ... t 1 is the maximum time between the occurrence of the actuation of the safeguard and the output signal achieving the OFF-state; t 2 is the stopping time, which is the maximum time required to terminate the hazardous machine function after the output signal from the safeguard achieves the OFF-state."
- "S = (K x T ) + C (2) where K = 2 000 mm/s; C = 8 (d – 14), but not less than 0; d is the sensor detection capability of the device in millimetres". "Equation (3) applies to all minimum distances of S up to and including 500 mm. The minimum value of S shall be 100 mm." Above 500 mm: "K = 1 600 mm/s ... the minimum value of S shall be 500 mm."
- Worked example in that article: T = 265 ms, d = 30 mm gives "S = (1 600 x 0.265) + 128 = 552 mm".
- For Guardline, t1 is camera exposure + frame transfer + inference + QNX decision + relay drop-out. At K = 2000 mm/s every 100 ms of t1 adds 200 mm to the zone (my arithmetic). A camera is not a tested ESPE with a fixed "d", so the C term has no defined value for us; that is a stated gap.
- Same ground in US law: 1910.217 uses 63 in/s = 1.6 m/s (A6), the same as ISO's lower K.

### C7. ISO 13850 emergency stop
Catalogue: https://www.iso.org/standard/59970.html, fetched 2026-11-05: "ISO 13850:2015 Standard specifies functional requirements and design principles for the emergency stop function on machinery, independent of the type of energy used." Stage "90.92 (To be revised)". "The requirements for the realization of the emergency stop function based on electrical/electronic technology are described in IEC 60204‑1."
- The latching and no-restart-on-release behaviour is stated in UK law, C4 (1.2.4.3): command "must be sustained by engagement of the emergency stop device until that engagement is specifically overridden ... disengaging the device must not restart the machinery but only permit restarting."
- ISO 13850's own clause text on latching and reset: UNVERIFIED (paywalled).

### C8. ISO 14119 interlocking
- iso.org catalogue page for ISO 14119:2024 could not be fetched (Cloudflare challenge). UNVERIFIED from the catalogue.
- Secondary: https://machinerysafety101.com/2025/12/17/guard-locking-and-iso-14119/, fetched 2026-11-05: "ISO 14119:2024, clause 3.3 defines a guard-locking device as: guard-locking device device intended to lock a guard in the closed position and to be linked to the control system". Relevance is limited; Guardline has no guard locking. It matters only if the camera stop is paired with an interlocked gate.

### C9. IEC 61496 (ESPE), IEC 61496-4 and IEC TS 62998 (vision-based protective devices)
- Could not fetch webstore.iec.ch catalogue pages for IEC 61496-1, IEC 61496-4-x or IEC TS 62998 (search is client-side; guessed IDs returned 404). UNVERIFIED.
- What we can cite: IFA Report 2/2017e names light curtains that satisfy "the requirements for Type 4 to IEC 61496-1 and IEC 61496-2, and for PL e", and says "The number, arrangement and height of the light beams must comply with EN ISO 13855 and IEC 62046." HSE L22 Appendix 1 lists "active opto-electronic devices such as light curtains" as protection devices.
- Claim discipline: a commodity camera plus a neural detector is not an IEC 61496 device. Do not call Guardline an ESPE or a "safety light curtain replacement".

### C10. Indicator and actuator colours (IEC 60204-1 clause 10)
Secondary, quoting IEC 60204-1:2016: https://machinerysafety101.com/2023/06/09/understanding-safety-functions-indicators-and-alarms/ ("Last updated on May 25th, 2026"), fetched 2026-11-05.
- Actuators (10.2.1): "Emergency Stop and Emergency Switching Off RED If a background exists immediately around the actuator , then this background shall be coloured YELLOW"; "START/ON WHITE, GREY, BLACK or GREEN with a preference for WHITE. RED shall not be used."; "Reset actuators BLUE, WHITE, GREY, or BLACK GREEN shall not be used."; "Abnormal conditions YELLOW".
- Indicator towers (10.3.2): "Indicating towers on machines should have the applicable colours in the following order from the top down; RED, YELLOW, BLUE, GREEN and WHITE."
- 10.4: "The colour of active emergency stop actuators shall remain RED regardless of the state of the illumination."
- Flashing (10.3.3): "to request immediate action; to indicate a discrepancy between the command and actual state ... (see IEC 60073 for recommended flashing rates and pulse/pause ratios)".
- The meanings in the indicator-light table (red = emergency, yellow = abnormal, blue = mandatory action, green = normal, white = neutral) sit in the article's "Table 4", which is an image. UNVERIFIED as quoted text. IEC 60073 itself: not fetched, UNVERIFIED.

### A9 (US addendum). OSHA Machine Guarding eTool, safeguarding devices
URL: https://www.osha.gov/etools/machine-guarding/introduction/devices, fetched 2026-11-05.
- "The photoelectric (optical) presence-sensing device uses a system of light sources and controls which can interrupt the machine's operating cycle. If the light field is broken, the machine stops and will not cycle. This device must be used only on machines which can be stopped before the worker can reach the danger area. The design and placement of the guard depends upon the time it takes to stop the mechanism and the speed at which the employee's hand can reach across the distance from the guard to the danger zone."
- Listed limitations: "Does not protect against mechanical failure"; "Limited to machines that can be stopped".

---

## Could not verify

- https://www.osha.gov/amputations (OSHA amputations topic page): returns "File Not Found" (404). Its figures are UNVERIFIED. The current NEP and the SIR report were used instead.
- https://www.bls.gov/iif/factsheets/amputations.htm: now lands on the IIF home page, so there is no amputations factsheet. Table R1 was used instead.
- OSHA top-10 citation counts per standard (FY2026 or earlier): the page gives the ranking only. UNVERIFIED.
- The superseded CPL 03-00-022 is archived; the 2005 BLS figures in OSHA 3170 (8,450 cases; machinery 60%) are old. Do not present them as current.
- ISO 13855:2024 formula text: only the 2005/2010-edition wording was available, via a secondary source. Whether 2024 changed K, C or the 100/500 mm limits is UNVERIFIED.
- ISO 13850 clause text on latching and reset; ISO 14119:2024 catalogue (Cloudflare block); IEC 62061 SIL/PFH bands. UNVERIFIED.
- IEC 61496-1/-4 and IEC TS 62998 (vision-based protective devices): catalogue pages not fetched. UNVERIFIED. Do not cite their scope or requirements.
- IEC 60204-1 indicator-light meanings (red emergency, yellow abnormal, blue mandatory, green normal, white neutral) and IEC 60073: the table is an image in the secondary source. UNVERIFIED as text. Actuator colours, tower order and flashing rules are verified (C10).
- Rockwell Safebook (Access Denied), Pilz (Cloudflare) and SICK guide (blocked): not used.
- HSE "kinds of accident" HTML page (404): the PDF and RIDKIND workbook were used instead.
- HSE fatal 2025/26 by kind in manufacturing only: not extracted; 2025/26 is not yet in RIDKIND.
