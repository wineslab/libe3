/*
 @licstart  The following is the entire license notice for the JavaScript code in this file.

 The MIT License (MIT)

 Copyright (C) 1997-2020 by Dimitri van Heesch

 Permission is hereby granted, free of charge, to any person obtaining a copy of this software
 and associated documentation files (the "Software"), to deal in the Software without restriction,
 including without limitation the rights to use, copy, modify, merge, publish, distribute,
 sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all copies or
 substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING
 BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

 @licend  The above is the entire license notice for the JavaScript code in this file
*/
var NAVTREE =
[
  [ "libe3", "index.html", [
    [ "libe3 - Vendor-Neutral E3AP C++ Library", "index.html", "index" ],
    [ "The io_uring link", "md_docs_2connectors_2uring.html", [
      [ "What a user can do with it", "md_docs_2connectors_2uring.html#autotoc_md11", null ],
      [ "Architecture", "md_docs_2connectors_2uring.html#autotoc_md12", [
        [ "Decisions, and what was not done", "md_docs_2connectors_2uring.html#autotoc_md13", null ]
      ] ],
      [ "Where it runs", "md_docs_2connectors_2uring.html#autotoc_md14", null ],
      [ "Enabling io_uring on a host that disables it", "md_docs_2connectors_2uring.html#autotoc_md15", null ],
      [ "Ring options", "md_docs_2connectors_2uring.html#autotoc_md16", null ],
      [ "Which setting to use", "md_docs_2connectors_2uring.html#autotoc_md17", null ],
      [ "For a real-time deployment", "md_docs_2connectors_2uring.html#autotoc_md18", null ],
      [ "Tests", "md_docs_2connectors_2uring.html#autotoc_md19", null ],
      [ "Measurements", "md_docs_2connectors_2uring.html#autotoc_md20", [
        [ "On the x86 server", "md_docs_2connectors_2uring.html#autotoc_md21", null ],
        [ "On the Arm virtual machine", "md_docs_2connectors_2uring.html#autotoc_md22", null ]
      ] ],
      [ "Deferred, with their cost", "md_docs_2connectors_2uring.html#autotoc_md23", null ]
    ] ],
    [ "Path A: the E3-only end-to-end loop", "md_docs_2control-loops_2path-a-e3-loop.html", [
      [ "Box order", "md_docs_2control-loops_2path-a-e3-loop.html#autotoc_md25", null ],
      [ "Forward leg: RAN to dApp (<span class=\"tt\">leg=ind_up</span>)", "md_docs_2control-loops_2path-a-e3-loop.html#autotoc_md26", [
        [ "Caveat on A6 and the wire", "md_docs_2control-loops_2path-a-e3-loop.html#autotoc_md27", null ]
      ] ],
      [ "Return leg: dApp to RAN (<span class=\"tt\">leg=ctrl_down</span> for control, <span class=\"tt\">report_up</span> for reports)", "md_docs_2control-loops_2path-a-e3-loop.html#autotoc_md28", [
        [ "Two distinct terminations", "md_docs_2control-loops_2path-a-e3-loop.html#autotoc_md29", null ]
      ] ],
      [ "Aggregates", "md_docs_2control-loops_2path-a-e3-loop.html#autotoc_md30", null ],
      [ "Deployment variants", "md_docs_2control-loops_2path-a-e3-loop.html#autotoc_md31", [
        [ "Comparing against a hand-rolled integration", "md_docs_2control-loops_2path-a-e3-loop.html#autotoc_md32", null ]
      ] ],
      [ "Not yet instrumented", "md_docs_2control-loops_2path-a-e3-loop.html#autotoc_md33", null ]
    ] ],
    [ "Path B: the full E2-E3 loop", "md_docs_2control-loops_2path-b-e2-e3-loop.html", [
      [ "Box order", "md_docs_2control-loops_2path-b-e2-e3-loop.html#autotoc_md35", null ],
      [ "The two RIC profiles", "md_docs_2control-loops_2path-b-e2-e3-loop.html#autotoc_md36", null ],
      [ "Report-up leg (<span class=\"tt\">leg=report_up</span>)", "md_docs_2control-loops_2path-b-e2-e3-loop.html#autotoc_md37", null ],
      [ "Policy-down leg (<span class=\"tt\">leg=policy_down</span>)", "md_docs_2control-loops_2path-b-e2-e3-loop.html#autotoc_md38", null ],
      [ "Mitigation leg (<span class=\"tt\">leg=mitigation</span>)", "md_docs_2control-loops_2path-b-e2-e3-loop.html#autotoc_md39", null ],
      [ "Aggregates", "md_docs_2control-loops_2path-b-e2-e3-loop.html#autotoc_md40", null ],
      [ "Joining: the <span class=\"tt\">sequenceId</span>", "md_docs_2control-loops_2path-b-e2-e3-loop.html#autotoc_md41", [
        [ "Where it shows up in the rings", "md_docs_2control-loops_2path-b-e2-e3-loop.html#autotoc_md42", null ]
      ] ],
      [ "Not yet instrumented", "md_docs_2control-loops_2path-b-e2-e3-loop.html#autotoc_md43", null ]
    ] ],
    [ "E2SM-DAPP: identity and registration", "md_docs_2e2sm-dapp_201-identity-and-registration.html", [
      [ "1. Identity", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md45", [
        [ "1.1 How the OID is built", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md46", null ],
        [ "1.2 Two things named \"RAN function ID\"", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md47", null ]
      ] ],
      [ "2. RAN function definition: what it contains", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md48", [
        [ "2.1 What a RAN sends", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md49", null ],
        [ "2.2 Who sets the name block", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md50", null ]
      ] ],
      [ "3. Announcement in E2 Setup and RIC Service Update", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md51", [
        [ "3.1 E2 Setup Request", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md52", null ],
        [ "3.2 RIC Service Update", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md53", null ]
      ] ],
      [ "4. Requirements for a RAN that announces E2SM-DAPP", "md_docs_2e2sm-dapp_201-identity-and-registration.html#autotoc_md54", null ]
    ] ],
    [ "E2SM-DAPP: E2AP information element mapping", "md_docs_2e2sm-dapp_202-ie-mapping.html", [
      [ "1. The elements at a glance", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md56", null ],
      [ "2. Which E2 service uses which format", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md57", [
        [ "2.1 Why INSERT, POLICY and QUERY are \"not used\"", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md58", null ],
        [ "2.2 Why there is no call process ID", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md59", null ]
      ] ],
      [ "3. Common types", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md60", null ],
      [ "4. Event trigger and action definition", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md61", [
        [ "4.1 <span class=\"tt\">E2SM-DAPP-EventTrigger</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md62", null ],
        [ "4.2 <span class=\"tt\">E2SM-DAPP-ActionDefinition</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md63", null ]
      ] ],
      [ "5. RAN function definition", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md64", [
        [ "5.1 <span class=\"tt\">RANfunction-Name</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md65", null ],
        [ "5.2 <span class=\"tt\">RANFunctionDefinition-Report</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md66", null ],
        [ "5.3 <span class=\"tt\">RANFunctionDefinition-Control</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md67", null ],
        [ "5.4 dApp E3 subscription list", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md68", null ]
      ] ],
      [ "6. Indication header and message", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md69", [
        [ "6.1 <span class=\"tt\">E2SM-DAPP-IndicationHeader</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md70", null ],
        [ "6.2 <span class=\"tt\">E2SM-DAPP-IndicationMessage</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md71", null ]
      ] ],
      [ "7. Control header, message, outcome", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md72", [
        [ "7.1 <span class=\"tt\">E2SM-DAPP-ControlHeader</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md73", null ],
        [ "7.2 <span class=\"tt\">E2SM-DAPP-ControlMessage</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md74", null ],
        [ "7.3 <span class=\"tt\">E2SM-DAPP-ControlOutcome</span>", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md75", null ]
      ] ],
      [ "8. The <span class=\"tt\">e3-control-outcome</span> payload", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md76", [
        [ "8.1 Who owns what", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md77", null ],
        [ "8.2 Worked example: the Spectrum service model", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md78", null ],
        [ "8.3 How a consumer reads it", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md79", null ],
        [ "8.4 How another service model adds its own outcome", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md80", null ]
      ] ],
      [ "9. Where the elements are produced and consumed", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md81", null ],
      [ "10. Other representations of the elements", "md_docs_2e2sm-dapp_202-ie-mapping.html#autotoc_md82", null ]
    ] ],
    [ "E2SM-DAPP: procedure flow", "md_docs_2e2sm-dapp_203-procedure-flow.html", [
      [ "Roles", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md84", null ],
      [ "Messages on the flow", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md85", null ],
      [ "Discovery: how an xApp learns the dApp ids", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md86", [
        [ "In the RAN function definition", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md87", null ],
        [ "When the set of dApps changes", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md88", null ],
        [ "In every report header", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md89", null ],
        [ "What discovery does not do", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md90", null ]
      ] ],
      [ "Subscription: pairing the xApp with the report stream", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md91", null ],
      [ "Indication delivery (report up)", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md92", null ],
      [ "Control relay and the deferred acknowledge", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md93", [
        [ "Policy down: from the xApp to the dApp", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md94", null ],
        [ "Mitigation: from the dApp back to the air", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md95", null ],
        [ "The E2 acknowledge is deferred to B19", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md96", null ],
        [ "The mitigation figure", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md97", null ]
      ] ],
      [ "The loop on the boxes", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md98", [
        [ "The sequence-id chain", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md99", null ],
        [ "The same flow as a sequence", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md100", null ]
      ] ],
      [ "Differences between implementations", "md_docs_2e2sm-dapp_203-procedure-flow.html#autotoc_md101", null ]
    ] ],
    [ "E2SM-DAPP: encoding", "md_docs_2e2sm-dapp_204-encoding.html", [
      [ "What is on the wire", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md103", [
        [ "The three rules that decide almost every byte", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md104", null ],
        [ "Encoding rules, by ASN.1 construct", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md105", null ],
        [ "Byte order, packing, length prefixes", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md106", null ],
        [ "A receiver that sees extension additions", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md107", null ]
      ] ],
      [ "Maximum sizes", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md108", null ],
      [ "Worked examples", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md109", [
        [ "<span class=\"tt\">et_f1</span> = <span class=\"tt\">00</span> (event trigger)", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md110", null ],
        [ "<span class=\"tt\">ad_style1</span> = <span class=\"tt\">00 01 01 00</span> (action definition, report style 1)", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md111", null ],
        [ "<span class=\"tt\">ih1_min</span> = <span class=\"tt\">00 00 ff 00 01 00 00 13 00 14 00 00</span> (indication header format 1, only mandatory fields)", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md112", null ],
        [ "<span class=\"tt\">ih1_full</span> = <span class=\"tt\">0e 00 ff 00 07 00 02 00 f1 10 20 04 d2 00 05 08 17 97 9c fe 3d 85 cd 15 01 2a</span>", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md113", null ],
        [ "<span class=\"tt\">ch1_min</span> = <span class=\"tt\">00 01 00 02</span> (control header, no timestamp, no sequence-id)", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md114", null ],
        [ "<span class=\"tt\">co1_full</span> = <span class=\"tt\">1c 08 17979cfe3d85cd15 01 2a 0a 10 20 30 40 50 60 70 80 90 a0</span> (control outcome, everything present)", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md115", null ],
        [ "Two APER layers nest in the control outcome", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md116", null ],
        [ "<span class=\"tt\">im1_small</span> = <span class=\"tt\">00 00 04 00 03 de ad be ef</span> (indication message format 1, 4 octets of payload)", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md117", null ],
        [ "<span class=\"tt\">im2_one</span> = <span class=\"tt\">20 00 01 00 01 00 00 01</span> (indication message format 2, one dApp, one function)", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md118", null ],
        [ "<span class=\"tt\">fd_min</span>, the smallest RAN function definition", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md119", null ]
      ] ],
      [ "Reference test vectors (full list)", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md120", null ],
      [ "Native types for the grammar types", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md121", null ],
      [ "Checking an encoding", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md122", null ],
      [ "Abstract syntax", "md_docs_2e2sm-dapp_204-encoding.html#autotoc_md123", null ]
    ] ],
    [ "E2SM-DAPP: semantics and constraints", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html", [
      [ "1. Numbering: formats and styles", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md125", null ],
      [ "2. Identifiers", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md126", null ],
      [ "3. Clocks and units", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md127", [
        [ "Whose clock is each timestamp on", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md128", null ]
      ] ],
      [ "4. Optional fields: absent is not an error", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md129", null ],
      [ "5. What is mandatory", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md130", null ],
      [ "6. Validation and error handling", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md131", [
        [ "6.1 On encode", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md132", null ],
        [ "6.2 On decode", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md133", null ],
        [ "6.3 Error paths in summary", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md134", null ]
      ] ],
      [ "7. Behavior on unknown ids and formats", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md135", null ],
      [ "8. Control semantics", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md136", [
        [ "8.1 What \"applied\" means, and what the acknowledge says", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md137", null ],
        [ "8.2 What a consumer shall do", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md138", null ],
        [ "8.3 Ordering and replacement", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md139", null ]
      ] ],
      [ "9. Rules that cross elements", "md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md140", null ]
    ] ],
    [ "E2SM-DAPP: code pointers and evidence", "md_docs_2e2sm-dapp_2code-pointers.html", [
      [ "Chapter README: Artifacts and code roots", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md142", [
        [ "Where each part is specified", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md143", null ],
        [ "Where the artifacts are", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md144", null ],
        [ "Related documents", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md145", null ],
        [ "Where the code references point", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md146", null ]
      ] ],
      [ "Chapter 1: Identity and registration (code evidence)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md147", [
        [ "Identity values and where they are defined", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md148", null ],
        [ "The OID comment", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md149", null ],
        [ "Two kinds of \"RAN function ID\"", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md150", null ],
        [ "Where the identity is written down (section 1.3 of the old text)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md151", null ],
        [ "What a real RAN sends (old section 2.1)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md152", null ],
        [ "What flexric's agent adds or replaces (old section 2.2)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md153", null ],
        [ "E2 Setup Request (old section 3.1)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md154", null ],
        [ "RIC Service Update (old section 3.2)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md155", null ],
        [ "Checklist notes (old section 4)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md156", null ]
      ] ],
      [ "Chapter 2: E2AP information element mapping (code evidence)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md157", [
        [ "Style numbers, formats and names (old section 2, \"Where each fact comes from\")", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md158", null ],
        [ "Why INSERT, POLICY and QUERY are \"not used\"", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md159", null ],
        [ "Why there is no call process ID", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md160", null ],
        [ "Common types", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md161", null ],
        [ "Event trigger and action definition", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md162", null ],
        [ "RAN function definition", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md163", null ],
        [ "Indication header", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md164", null ],
        [ "Control header and outcome", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md165", null ],
        [ "The Spectrum outcome worked example (old section 8.2)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md166", null ],
        [ "How a consumer reads the outcome (old section 8.3)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md167", null ],
        [ "E3 RAN function id registry (old section 8.4)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md168", null ],
        [ "Where the elements are produced and consumed (old section 9)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md169", null ],
        [ "The same elements in libe3 and OCUDU (old section 10)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md170", null ]
      ] ],
      [ "Chapter 3: Procedure flow (code evidence moved out of 03-procedure-flow.md)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md171", [
        [ "The cast: who is who in the code", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md172", null ],
        [ "Every message on the flow", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md173", null ],
        [ "Discovery: the RAN function definition (E2 Setup and RIC Service Update)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md174", null ],
        [ "When the set of dApps changes", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md175", null ],
        [ "Discovery in every report header", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md176", null ],
        [ "What discovery does not do", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md177", null ],
        [ "Subscription", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md178", null ],
        [ "Indication delivery (report up)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md179", null ],
        [ "Control relay: policy down", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md180", null ],
        [ "Control relay: mitigation back to the air", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md181", null ],
        [ "The deferred acknowledge", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md182", null ],
        [ "The mitigation figure", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md183", null ],
        [ "The sequence-id chain", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md184", null ],
        [ "The same flow in each implementation", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md185", null ]
      ] ],
      [ "Chapter 4: Encoding (code evidence moved out of 04-encoding.md)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md186", [
        [ "What is on the wire", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md187", null ],
        [ "Byte order, packing, length prefixes", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md188", null ],
        [ "A receiver that sees extension additions", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md189", null ],
        [ "Implementation limits tighter than the grammar", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md190", null ],
        [ "Worked examples: where the bytes come from", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md191", null ],
        [ "Golden vectors (full list)", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md192", null ],
        [ "The type map across implementations", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md193", [
          [ "Type names", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md194", null ],
          [ "How the same field is held", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md195", null ],
          [ "The struct layout of flexric is an ABI", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md196", null ]
        ] ],
        [ "Build switches", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md197", [
          [ "flexric: <span class=\"tt\">SM_ENCODING_DAPP</span>", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md198", null ],
          [ "libe3: <span class=\"tt\">LIBE3_ENABLE_E2SM_DAPP</span>", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md199", null ],
          [ "OCUDU: <span class=\"tt\">e2sm_dapp_enabled</span>", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md200", null ]
        ] ],
        [ "Reproducing and checking an encoding", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md201", null ]
      ] ],
      [ "Chapter 5: Semantics and constraints", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md202", [
        [ "1. Numbering: formats and styles", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md203", null ],
        [ "2. Identifiers", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md204", null ],
        [ "3. Clocks and units", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md205", null ],
        [ "Whose clock is each timestamp on", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md206", null ],
        [ "4. Optional fields: absent is not an error", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md207", null ],
        [ "5. What the code treats as mandatory", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md208", null ],
        [ "6. What each implementation checks", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md209", [
          [ "6.1 On encode", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md210", null ],
          [ "6.2 On decode", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md211", null ],
          [ "6.3 Error paths in summary", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md212", null ]
        ] ],
        [ "7. Behavior on unknown ids and formats", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md213", null ],
        [ "8. Control semantics", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md214", [
          [ "8.1 What \"applied\" means, and what the acknowledge says", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md215", null ],
          [ "8.2 What a consumer must do", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md216", null ],
          [ "8.3 Ordering and replacement", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md217", null ]
        ] ],
        [ "9. Rules that cross elements", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md218", null ]
      ] ],
      [ "Chapter 6: Discrepancies, TODOs and dead code", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md219", [
        [ "1. Dead code", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md220", null ],
        [ "2. Where the grammar and the code disagree", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md221", null ],
        [ "3. Aborts and error handling in flexric", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md222", null ],
        [ "4. Consumers", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md223", null ],
        [ "5. Differences between the implementations", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md224", [
          [ "5.1 OCUDU's E2 module against flexric and OAI", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md225", null ],
          [ "5.2 OCUDU runtime helpers the port works around", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md226", null ]
        ] ],
        [ "6. What the golden vectors prove and what they do not", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md227", null ],
        [ "7. Open items", "md_docs_2e2sm-dapp_2code-pointers.html#autotoc_md228", null ]
      ] ]
    ] ],
    [ "E2SM-DAPP: integrator guide", "md_docs_2e2sm-dapp_2integrator-guide.html", [
      [ "Choose a route", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md230", null ],
      [ "Route A: link libe3", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md231", [
        [ "Build and install libe3", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md232", null ],
        [ "Use it from CMake", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md233", null ],
        [ "C++: pack an indication header and indication message", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md234", null ],
        [ "C++: unpack a control and read it", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md235", null ],
        [ "C++: build the control outcome (the RAN side of an acknowledge)", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md236", null ],
        [ "C: the same, from C", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md237", null ]
      ] ],
      [ "Route B: run asn1c yourself", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md238", [
        [ "The asn1c you must use", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md239", null ],
        [ "The exact flags", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md240", null ],
        [ "Compile definitions and layout", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md241", null ]
      ] ],
      [ "Route C: a hand-written codec (OCUDU)", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md242", null ],
      [ "The OCUDU to libe3 C++ interface", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md243", null ],
      [ "The contract: the golden vectors", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md244", [
        [ "The shared test-fixture technique", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md245", null ],
        [ "Reproducing the golden vectors", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md246", null ]
      ] ],
      [ "Checklist for a new stack", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md247", null ],
      [ "What is deliberately not here", "md_docs_2e2sm-dapp_2integrator-guide.html#autotoc_md248", null ]
    ] ],
    [ "E3AP: identity and registration", "md_docs_2e3ap_201-identity-and-registration.html", [
      [ "Identity", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md265", [
        [ "Two sides of one interface", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md266", null ],
        [ "Identifiers", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md267", null ]
      ] ],
      [ "Links and transports", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md268", [
        [ "The three channels", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md269", null ],
        [ "Default endpoints", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md270", null ]
      ] ],
      [ "How a dApp registers", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md271", [
        [ "What the RAN function list holds", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md272", null ]
      ] ],
      [ "Requirements for an E3 Agent", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md273", null ],
      [ "Related", "md_docs_2e3ap_201-identity-and-registration.html#autotoc_md274", null ]
    ] ],
    [ "E3AP: information elements", "md_docs_2e3ap_202-ie-mapping.html", [
      [ "The messages at a glance", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md276", null ],
      [ "Common types", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md277", null ],
      [ "E3-PDU", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md278", null ],
      [ "E3-SetupRequest", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md279", null ],
      [ "E3-SetupResponse", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md280", null ],
      [ "E3-RanFunctionDefinition", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md281", null ],
      [ "E3-SubscriptionRequest", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md282", null ],
      [ "E3-SubscriptionResponse", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md283", null ],
      [ "E3-SubscriptionDelete", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md284", null ],
      [ "E3-IndicationMessage", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md285", null ],
      [ "E3-DAppControlAction", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md286", null ],
      [ "E3-DAppReport", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md287", null ],
      [ "E3-XAppControlAction", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md288", null ],
      [ "E3-ReleaseMessage", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md289", null ],
      [ "E3-MessageAck", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md290", null ],
      [ "E3-ControlResponse", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md291", null ],
      [ "Presence notation", "md_docs_2e3ap_202-ie-mapping.html#autotoc_md292", null ]
    ] ],
    [ "E3AP: procedure flow", "md_docs_2e3ap_203-procedure-flow.html", [
      [ "Roles", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md294", null ],
      [ "Messages on the flow", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md295", null ],
      [ "Setup", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md296", [
        [ "Purpose", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md297", null ],
        [ "Procedure", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md298", null ],
        [ "Successful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md299", null ],
        [ "Unsuccessful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md300", null ],
        [ "Abnormal conditions", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md301", null ]
      ] ],
      [ "Subscription", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md302", [
        [ "Purpose", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md303", null ],
        [ "Procedure", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md304", null ],
        [ "Successful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md305", null ],
        [ "Unsuccessful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md306", null ],
        [ "Abnormal conditions", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md307", null ]
      ] ],
      [ "Subscription delete", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md308", [
        [ "Purpose", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md309", null ],
        [ "Procedure", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md310", null ],
        [ "Successful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md311", null ],
        [ "Unsuccessful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md312", null ],
        [ "Abnormal conditions", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md313", null ]
      ] ],
      [ "Indication", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md314", [
        [ "Purpose", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md315", null ],
        [ "Procedure", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md316", null ],
        [ "Successful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md317", null ],
        [ "Unsuccessful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md318", null ],
        [ "Abnormal conditions", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md319", null ]
      ] ],
      [ "dApp Control", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md320", [
        [ "Purpose", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md321", null ],
        [ "Procedure", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md322", null ],
        [ "Successful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md323", null ],
        [ "Unsuccessful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md324", null ],
        [ "Abnormal conditions", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md325", null ]
      ] ],
      [ "dApp Report", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md326", [
        [ "Purpose", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md327", null ],
        [ "Procedure", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md328", null ],
        [ "Successful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md329", null ],
        [ "Unsuccessful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md330", null ],
        [ "Abnormal conditions", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md331", null ]
      ] ],
      [ "xApp Control", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md332", [
        [ "Purpose", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md333", null ],
        [ "Procedure", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md334", null ],
        [ "Successful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md335", null ],
        [ "Unsuccessful operation", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md336", null ],
        [ "Abnormal conditions", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md337", null ]
      ] ],
      [ "Release", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md338", [
        [ "Purpose", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md339", null ],
        [ "Procedure from the dApp", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md340", null ],
        [ "Procedure from the E3 Agent", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md341", null ],
        [ "Abnormal conditions", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md342", null ]
      ] ],
      [ "The sequence identifier chain", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md343", null ],
      [ "Threads and queues", "md_docs_2e3ap_203-procedure-flow.html#autotoc_md344", null ]
    ] ],
    [ "E3AP: encoding", "md_docs_2e3ap_204-encoding.html", [
      [ "What is on the wire", "md_docs_2e3ap_204-encoding.html#autotoc_md346", null ],
      [ "APER", "md_docs_2e3ap_204-encoding.html#autotoc_md347", [
        [ "The rules that decide almost every byte", "md_docs_2e3ap_204-encoding.html#autotoc_md348", null ],
        [ "Rules for each construct", "md_docs_2e3ap_204-encoding.html#autotoc_md349", null ],
        [ "Worked examples", "md_docs_2e3ap_204-encoding.html#autotoc_md350", null ],
        [ "Size of the encoding", "md_docs_2e3ap_204-encoding.html#autotoc_md351", null ],
        [ "A receiver that sees extension additions", "md_docs_2e3ap_204-encoding.html#autotoc_md352", null ]
      ] ],
      [ "JSON", "md_docs_2e3ap_204-encoding.html#autotoc_md353", null ],
      [ "Protobuf", "md_docs_2e3ap_204-encoding.html#autotoc_md354", null ],
      [ "Framing on each link", "md_docs_2e3ap_204-encoding.html#autotoc_md355", [
        [ "ZeroMQ", "md_docs_2e3ap_204-encoding.html#autotoc_md356", null ],
        [ "POSIX sockets", "md_docs_2e3ap_204-encoding.html#autotoc_md357", [
          [ "IPC", "md_docs_2e3ap_204-encoding.html#autotoc_md358", null ],
          [ "TCP", "md_docs_2e3ap_204-encoding.html#autotoc_md359", null ],
          [ "SCTP", "md_docs_2e3ap_204-encoding.html#autotoc_md360", null ]
        ] ]
      ] ],
      [ "Size limits", "md_docs_2e3ap_204-encoding.html#autotoc_md361", null ],
      [ "Abstract syntax", "md_docs_2e3ap_204-encoding.html#autotoc_md362", null ]
    ] ],
    [ "E3AP: semantics and constraints", "md_docs_2e3ap_205-semantics-and-constraints.html", [
      [ "Units and ranges", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md364", null ],
      [ "Clocks", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md365", null ],
      [ "Absent versus zero", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md366", null ],
      [ "What is mandatory", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md367", null ],
      [ "Validation", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md368", null ],
      [ "Handling of unknown, unforeseen and erroneous data", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md369", [
        [ "Abstract syntax errors", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md370", null ],
        [ "Unexpected messages", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md371", null ],
        [ "Unknown extension additions", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md372", null ],
        [ "Unknown response codes", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md373", null ],
        [ "Unknown cause", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md374", null ],
        [ "Unknown RAN function or stopped service model", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md375", null ],
        [ "Queues that are full", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md376", null ],
        [ "Lost links", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md377", null ]
      ] ],
      [ "Identifiers over time", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md378", null ],
      [ "Subscription time", "md_docs_2e3ap_205-semantics-and-constraints.html#autotoc_md379", null ]
    ] ],
    [ "E3AP: integrator guide", "md_docs_2e3ap_2integrator-guide.html", [
      [ "Choose a route", "md_docs_2e3ap_2integrator-guide.html#autotoc_md381", null ],
      [ "Configuration of the library", "md_docs_2e3ap_2integrator-guide.html#autotoc_md382", null ],
      [ "Where each claim comes from", "md_docs_2e3ap_2integrator-guide.html#autotoc_md383", [
        [ "Identity and links (chapter 01)", "md_docs_2e3ap_2integrator-guide.html#autotoc_md384", null ],
        [ "Procedures (chapter 03)", "md_docs_2e3ap_2integrator-guide.html#autotoc_md385", null ],
        [ "Encoding and framing (chapter 04)", "md_docs_2e3ap_2integrator-guide.html#autotoc_md386", null ],
        [ "The pinned vectors", "md_docs_2e3ap_2integrator-guide.html#autotoc_md387", null ]
      ] ],
      [ "Stale comments in the code", "md_docs_2e3ap_2integrator-guide.html#autotoc_md388", null ],
      [ "Checklist for a new E3 Agent", "md_docs_2e3ap_2integrator-guide.html#autotoc_md389", null ]
    ] ],
    [ "E3SM services", "md_docs_2e3sm_2l1-kpm_201-services.html", [
      [ "General", "md_docs_2e3sm_2l1-kpm_201-services.html#autotoc_md405", null ],
      [ "Telemetry service", "md_docs_2e3sm_2l1-kpm_201-services.html#autotoc_md406", null ],
      [ "Control service", "md_docs_2e3sm_2l1-kpm_201-services.html#autotoc_md407", null ],
      [ "Message flow", "md_docs_2e3sm_2l1-kpm_201-services.html#autotoc_md408", null ]
    ] ],
    [ "RAN function service model description", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html", [
      [ "RAN function overview", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md410", null ],
      [ "Supported E3 services", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md411", [
        [ "Telemetry", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md412", null ],
        [ "Control", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md413", null ]
      ] ],
      [ "Indication paths", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md414", null ],
      [ "Structure of an indication", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md415", null ],
      [ "Data delivery", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md416", null ],
      [ "Procedures", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md417", [
        [ "Setup", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md418", null ],
        [ "Subscription", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md419", null ],
        [ "Indication", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md420", null ],
        [ "Set Subscription Data", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md421", null ],
        [ "Subscription delete and release", "md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md422", null ]
      ] ]
    ] ],
    [ "RAN function description", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html", [
      [ "Description", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md424", null ],
      [ "RAN function identity", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md425", null ],
      [ "Telemetry identifiers", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md426", [
        [ "General", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md427", null ],
        [ "Shared identifiers", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md428", null ],
        [ "PUSCH path identifiers", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md429", null ],
        [ "SRS path identifiers", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md430", null ],
        [ "Additional identifiers", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md431", null ]
      ] ],
      [ "Shared memory streams", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md432", null ],
      [ "Control identifiers", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md433", null ],
      [ "Supported E3AP messages and service model IEs", "md_docs_2e3sm_2l1-kpm_203-ran-function-description.html#autotoc_md434", null ]
    ] ],
    [ "Elements for E3SM service model", "md_docs_2e3sm_2l1-kpm_204-elements.html", [
      [ "General", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md436", null ],
      [ "Message functional definition and content", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md437", [
        [ "Messages for E3 functional procedures", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md438", [
          [ "INDICATION DATA IE", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md439", null ],
          [ "CELL DATA IE", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md440", null ],
          [ "UE DATA IE", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md441", null ],
          [ "CONTROL DATA IE", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md442", null ],
          [ "SUBSCRIPTION DATA IE", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md443", null ]
        ] ],
        [ "Messages for E3 global procedures", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md444", [
          [ "RAN FUNCTION DATA IE", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md445", null ],
          [ "STREAM DESCRIPTOR IE", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md446", null ]
        ] ]
      ] ],
      [ "Information element definitions", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md447", [
        [ "General", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md448", null ],
        [ "Float32", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md449", null ],
        [ "Complex32", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md450", null ],
        [ "Uint32", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md451", null ],
        [ "RNTI", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md452", null ],
        [ "Physical Cell ID", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md453", null ],
        [ "Symbol Bitmap", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md454", null ],
        [ "Telemetry Identifier", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md455", null ],
        [ "Timestamp", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md456", null ],
        [ "Shared Memory Reference", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md457", null ],
        [ "UE Reference", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md458", null ],
        [ "Stream Status", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md459", null ],
        [ "Delivery", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md460", null ],
        [ "Shared Memory Information", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md461", null ],
        [ "Inline Information", "md_docs_2e3sm_2l1-kpm_204-elements.html#autotoc_md462", null ]
      ] ]
    ] ],
    [ "Information element abstract syntax (with ASN.1)", "md_docs_2e3sm_2l1-kpm_205-abstract-syntax.html", [
      [ "General", "md_docs_2e3sm_2l1-kpm_205-abstract-syntax.html#autotoc_md464", null ],
      [ "Information element definitions", "md_docs_2e3sm_2l1-kpm_205-abstract-syntax.html#autotoc_md465", null ]
    ] ],
    [ "Encoding of the service model IEs", "md_docs_2e3sm_2l1-kpm_206-encoding.html", [
      [ "Encoding", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md467", [
        [ "Choice of encoding", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md468", null ],
        [ "APER", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md469", null ]
      ] ],
      [ "JSON encoding", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md470", [
        [ "General", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md471", null ],
        [ "INDICATION DATA, CELL DATA and UE DATA", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md472", null ],
        [ "RAN FUNCTION DATA", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md473", null ],
        [ "SUBSCRIPTION DATA and CONTROL DATA", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md474", null ]
      ] ],
      [ "Size limits", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md475", [
        [ "Limits", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md476", null ],
        [ "Indications above the limits", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md477", null ],
        [ "Typical sizes", "md_docs_2e3sm_2l1-kpm_206-encoding.html#autotoc_md478", null ]
      ] ]
    ] ],
    [ "Handling of unknown, unforeseen and erroneous protocol data", "md_docs_2e3sm_2l1-kpm_207-error-handling.html", [
      [ "General", "md_docs_2e3sm_2l1-kpm_207-error-handling.html#autotoc_md480", null ],
      [ "Abstract syntax errors", "md_docs_2e3sm_2l1-kpm_207-error-handling.html#autotoc_md481", null ],
      [ "Unknown fields and values", "md_docs_2e3sm_2l1-kpm_207-error-handling.html#autotoc_md482", null ],
      [ "Fields that do not match the subscription", "md_docs_2e3sm_2l1-kpm_207-error-handling.html#autotoc_md483", null ],
      [ "Erroneous control actions", "md_docs_2e3sm_2l1-kpm_207-error-handling.html#autotoc_md484", null ],
      [ "Erroneous shared memory references", "md_docs_2e3sm_2l1-kpm_207-error-handling.html#autotoc_md485", null ],
      [ "Indications that arrive late", "md_docs_2e3sm_2l1-kpm_207-error-handling.html#autotoc_md486", null ]
    ] ],
    [ "Shared memory region", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html", [
      [ "General", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md488", null ],
      [ "Region layout", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md489", null ],
      [ "Header", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md490", null ],
      [ "Rows, buffers and reuse", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md491", null ],
      [ "Location of the data", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md492", null ],
      [ "Data formats", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md493", [
        [ "IQ samples", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md494", null ],
        [ "PUSCH PDU data", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md495", null ],
        [ "PUSCH channel estimates", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md496", null ],
        [ "SRS IQ samples", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md497", null ],
        [ "SRS channel estimates", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md498", null ],
        [ "SRS SNR of each PRG", "md_docs_2e3sm_2l1-kpm_2annex-a-shared-memory.html#autotoc_md499", null ]
      ] ]
    ] ],
    [ "Example message exchange", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html", [
      [ "General", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md501", null ],
      [ "IQ samples of one cell", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md502", null ],
      [ "UE metrics with a UE filter", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md503", [
        [ "Step 1: SETUP REQUEST", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md504", null ],
        [ "Step 2: SETUP RESPONSE", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md505", null ],
        [ "Step 3: SUBSCRIPTION REQUEST", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md506", null ],
        [ "Step 4: SUBSCRIPTION RESPONSE", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md507", null ],
        [ "Step 5: INDICATION MESSAGE", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md508", null ],
        [ "Step 6: dApp CONTROL ACTION", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md509", null ],
        [ "Step 7: CONTROL RESPONSE", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md510", null ],
        [ "Step 8: INDICATION MESSAGE", "md_docs_2e3sm_2l1-kpm_2annex-b-examples.html#autotoc_md511", null ]
      ] ]
    ] ],
    [ "Open items", "md_docs_2e3sm_2l1-kpm_2annex-c-open-items.html", [
      [ "General", "md_docs_2e3sm_2l1-kpm_2annex-c-open-items.html#autotoc_md513", null ],
      [ "Interaction with E3AP", "md_docs_2e3sm_2l1-kpm_2annex-c-open-items.html#autotoc_md514", null ],
      [ "Content of the service model", "md_docs_2e3sm_2l1-kpm_2annex-c-open-items.html#autotoc_md515", null ],
      [ "Shared memory region", "md_docs_2e3sm_2l1-kpm_2annex-c-open-items.html#autotoc_md516", null ],
      [ "Protocol Buffers form of existing E3 Agents", "md_docs_2e3sm_2l1-kpm_2annex-c-open-items.html#autotoc_md517", null ]
    ] ],
    [ "E3SM-L1-KPM: integrator guide", "md_docs_2e3sm_2l1-kpm_2integrator-guide.html", [
      [ "Code roots", "md_docs_2e3sm_2l1-kpm_2integrator-guide.html#autotoc_md519", null ],
      [ "Where the pieces are", "md_docs_2e3sm_2l1-kpm_2integrator-guide.html#autotoc_md520", null ],
      [ "For a RAN", "md_docs_2e3sm_2l1-kpm_2integrator-guide.html#autotoc_md521", [
        [ "Steps", "md_docs_2e3sm_2l1-kpm_2integrator-guide.html#autotoc_md522", null ],
        [ "Things that bite", "md_docs_2e3sm_2l1-kpm_2integrator-guide.html#autotoc_md523", null ]
      ] ],
      [ "For a dApp", "md_docs_2e3sm_2l1-kpm_2integrator-guide.html#autotoc_md524", null ],
      [ "Evidence for the items of Annex C", "md_docs_2e3sm_2l1-kpm_2integrator-guide.html#autotoc_md525", null ],
      [ "Code notes", "md_docs_2e3sm_2l1-kpm_2integrator-guide.html#autotoc_md526", null ]
    ] ],
    [ "E3SM-SPEC: identity and registration", "md_docs_2e3sm_2spectrum_201-identity-and-registration.html", [
      [ "Identity", "md_docs_2e3sm_2spectrum_201-identity-and-registration.html#autotoc_md545", null ],
      [ "Telemetry and control identifiers", "md_docs_2e3sm_2spectrum_201-identity-and-registration.html#autotoc_md546", null ],
      [ "The RAN function data", "md_docs_2e3sm_2spectrum_201-identity-and-registration.html#autotoc_md547", null ],
      [ "How a dApp finds the service model", "md_docs_2e3sm_2spectrum_201-identity-and-registration.html#autotoc_md548", null ],
      [ "What a RAN shall provide", "md_docs_2e3sm_2spectrum_201-identity-and-registration.html#autotoc_md549", null ],
      [ "Lifecycle", "md_docs_2e3sm_2spectrum_201-identity-and-registration.html#autotoc_md550", null ]
    ] ],
    [ "E3SM-SPEC: information elements", "md_docs_2e3sm_2spectrum_202-ie-mapping.html", [
      [ "Overview", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md552", null ],
      [ "RAN function data", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md553", null ],
      [ "Indication", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md554", [
        [ "Sensing indication", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md555", null ],
        [ "Cell configuration indication", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md556", null ]
      ] ],
      [ "dApp control", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md557", [
        [ "Envelope", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md558", null ],
        [ "PRB block control", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md559", null ],
        [ "Sensing policy control", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md560", null ]
      ] ],
      [ "dApp report", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md561", null ],
      [ "xApp control", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md562", null ],
      [ "Apply outcome", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md563", null ],
      [ "Constants", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md564", null ],
      [ "The sensing ring", "md_docs_2e3sm_2spectrum_202-ie-mapping.html#autotoc_md565", null ]
    ] ],
    [ "E3SM-SPEC: procedures", "md_docs_2e3sm_2spectrum_203-procedure-flow.html", [
      [ "Overview", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md567", null ],
      [ "Subscription", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md568", [
        [ "Purpose", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md569", null ],
        [ "Procedure text", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md570", null ],
        [ "Successful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md571", null ],
        [ "Unsuccessful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md572", null ],
        [ "Abnormal conditions", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md573", null ]
      ] ],
      [ "Sensing indication", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md574", [
        [ "Purpose", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md575", null ],
        [ "Procedure text", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md576", null ],
        [ "Successful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md577", null ],
        [ "Unsuccessful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md578", null ],
        [ "Abnormal conditions", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md579", null ]
      ] ],
      [ "Cell configuration indication", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md580", [
        [ "Purpose", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md581", null ],
        [ "Procedure text", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md582", null ],
        [ "Successful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md583", null ],
        [ "Unsuccessful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md584", null ],
        [ "Abnormal conditions", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md585", null ]
      ] ],
      [ "PRB block control", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md586", [
        [ "Purpose", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md587", null ],
        [ "Procedure text", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md588", null ],
        [ "Successful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md589", null ],
        [ "Unsuccessful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md590", null ],
        [ "Abnormal conditions", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md591", null ]
      ] ],
      [ "Sensing policy control", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md592", [
        [ "Purpose", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md593", null ],
        [ "Procedure text", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md594", null ],
        [ "Successful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md595", null ],
        [ "Unsuccessful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md596", null ],
        [ "Abnormal conditions", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md597", null ]
      ] ],
      [ "dApp report", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md598", [
        [ "Purpose", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md599", null ],
        [ "Procedure text", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md600", null ],
        [ "Successful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md601", null ],
        [ "Unsuccessful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md602", null ],
        [ "Abnormal conditions", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md603", null ]
      ] ],
      [ "xApp control relay", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md604", [
        [ "Purpose", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md605", null ],
        [ "Procedure text", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md606", null ],
        [ "Successful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md607", null ],
        [ "Unsuccessful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md608", null ],
        [ "Abnormal conditions", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md609", null ]
      ] ],
      [ "Apply outcome", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md610", [
        [ "Purpose", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md611", null ],
        [ "Procedure text", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md612", null ],
        [ "Successful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md613", null ],
        [ "Unsuccessful operation", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md614", null ],
        [ "Abnormal conditions", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md615", null ]
      ] ],
      [ "Service model stop", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md616", null ],
      [ "The loop from end to end", "md_docs_2e3sm_2spectrum_203-procedure-flow.html#autotoc_md617", null ]
    ] ],
    [ "E3SM-SPEC: encoding", "md_docs_2e3sm_2spectrum_204-encoding.html", [
      [ "Principles", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md619", null ],
      [ "APER", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md620", [
        [ "Extension marker and extension alternative", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md621", null ]
      ] ],
      [ "JSON", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md622", [
        [ "RAN function data", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md623", null ],
        [ "Indication", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md624", null ],
        [ "Sensing indication", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md625", null ],
        [ "Cell configuration indication", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md626", null ],
        [ "dApp control", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md627", null ],
        [ "Unknown keys and ranges", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md628", null ],
        [ "dApp report and xApp control", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md629", null ]
      ] ],
      [ "Protocol Buffers", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md630", null ],
      [ "Carrying in E3AP", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md631", null ],
      [ "Size limits", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md632", null ],
      [ "Abstract syntax with ASN.1", "md_docs_2e3sm_2spectrum_204-encoding.html#autotoc_md633", null ]
    ] ],
    [ "E3SM-SPEC: semantics and constraints", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html", [
      [ "Units", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md635", null ],
      [ "Clocks", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md636", null ],
      [ "Absent and zero", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md637", null ],
      [ "PRB block semantics", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md638", null ],
      [ "Limits of a PRB block", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md639", null ],
      [ "Sensing policy semantics", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md640", null ],
      [ "What does and does not touch the radio", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md641", null ],
      [ "Validation", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md642", null ],
      [ "Unknown identifiers and alternatives", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md643", null ],
      [ "Concurrency and freshness of the ring", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md644", null ],
      [ "What is mandatory", "md_docs_2e3sm_2spectrum_205-semantics-and-constraints.html#autotoc_md645", null ]
    ] ],
    [ "E3SM-SPEC: example message exchange", "md_docs_2e3sm_2spectrum_207-examples.html", [
      [ "General", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md647", null ],
      [ "PRB block loop with an xApp", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md648", [
        [ "Step 1: E3 SETUP REQUEST", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md649", null ],
        [ "Step 2: E3 SETUP RESPONSE", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md650", null ],
        [ "Step 3: E3 SUBSCRIPTION REQUEST", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md651", null ],
        [ "Step 4: E3 SUBSCRIPTION RESPONSE", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md652", null ],
        [ "Step 5: E3 INDICATION MESSAGE, cell configuration", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md653", null ],
        [ "Step 6: E3 INDICATION MESSAGE, sensing", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md654", null ],
        [ "Step 7: E3 dApp REPORT", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md655", null ],
        [ "Step 8: E3 xApp CONTROL ACTION", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md656", null ],
        [ "Step 9: E3 dApp CONTROL ACTION", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md657", null ],
        [ "Step 10: E3 CONTROL RESPONSE", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md658", null ]
      ] ],
      [ "Apply outcome", "md_docs_2e3sm_2spectrum_207-examples.html#autotoc_md659", null ]
    ] ],
    [ "E3SM-SPEC: integrator guide", "md_docs_2e3sm_2spectrum_2integrator-guide.html", [
      [ "Where the code references point", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md661", null ],
      [ "Artifacts", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md662", null ],
      [ "The RAN side", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md663", [
        [ "Register the service model", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md664", null ],
        [ "Telemetry", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md665", null ],
        [ "Controls", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md666", null ],
        [ "The report and the xApp control", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md667", null ],
        [ "The apply outcome", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md668", null ]
      ] ],
      [ "The dApp side", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md669", null ],
      [ "The xApp side", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md670", null ],
      [ "Evidence for the discrepancies", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md671", null ],
      [ "Tests", "md_docs_2e3sm_2spectrum_2integrator-guide.html#autotoc_md672", null ]
    ] ],
    [ "Interoperability", "md_docs_2interop.html", [
      [ "What pairs with what", "md_docs_2interop.html#autotoc_md688", null ],
      [ "JSON as libe3 speaks it", "md_docs_2interop.html#autotoc_md689", null ],
      [ "Field contracts", "md_docs_2interop.html#autotoc_md690", null ],
      [ "RAN function ids", "md_docs_2interop.html#autotoc_md691", null ],
      [ "Conformance fixtures", "md_docs_2interop.html#autotoc_md692", null ],
      [ "When the RAN goes away", "md_docs_2interop.html#autotoc_md693", null ],
      [ "The answer to a dApp control", "md_docs_2interop.html#autotoc_md694", null ],
      [ "Known differences", "md_docs_2interop.html#autotoc_md695", null ],
      [ "Found while writing the specifications", "md_docs_2interop.html#autotoc_md696", [
        [ "E3AP", "md_docs_2interop.html#autotoc_md697", null ],
        [ "E3 service models", "md_docs_2interop.html#autotoc_md698", null ],
        [ "E2SM-DAPP", "md_docs_2interop.html#autotoc_md699", null ]
      ] ],
      [ "Aerial: what to change to align", "md_docs_2interop.html#autotoc_md700", null ],
      [ "OCUDU: what to change to align", "md_docs_2interop.html#autotoc_md701", null ],
      [ "Change ledger", "md_docs_2interop.html#autotoc_md702", null ]
    ] ],
    [ "Tuning for latency: the suggested configuration", "md_docs_2tuning.html", [
      [ "Suggested configuration", "md_docs_2tuning.html#autotoc_md704", null ],
      [ "What was measured", "md_docs_2tuning.html#autotoc_md705", null ],
      [ "Why pinning used to cost a round trip, and what changed", "md_docs_2tuning.html#autotoc_md706", null ],
      [ "Not covered", "md_docs_2tuning.html#autotoc_md707", null ]
    ] ],
    [ "Latency recording (latrec)", "md_docs_2utilities_2latrec.html", [
      [ "Why a ring, and why one gate", "md_docs_2utilities_2latrec.html#autotoc_md709", [
        [ "Matching the flag downstream", "md_docs_2utilities_2latrec.html#autotoc_md710", null ],
        [ "Python (libe3py)", "md_docs_2utilities_2latrec.html#autotoc_md711", null ],
        [ "Where the rings go", "md_docs_2utilities_2latrec.html#autotoc_md712", null ]
      ] ],
      [ "Clock model", "md_docs_2utilities_2latrec.html#autotoc_md713", null ],
      [ "Ring naming and sizing", "md_docs_2utilities_2latrec.html#autotoc_md714", null ],
      [ "Stage catalog", "md_docs_2utilities_2latrec.html#autotoc_md715", [
        [ "Joining across components", "md_docs_2utilities_2latrec.html#autotoc_md716", null ],
        [ "Attribution, and where the ring name stops being enough", "md_docs_2utilities_2latrec.html#autotoc_md717", [
          [ "Possible follow-up: tier-aware attribution", "md_docs_2utilities_2latrec.html#autotoc_md718", null ]
        ] ],
        [ "Granularity, and adding an identifier", "md_docs_2utilities_2latrec.html#autotoc_md719", null ]
      ] ],
      [ "Capture → CSV workflow", "md_docs_2utilities_2latrec.html#autotoc_md720", null ],
      [ "CI overhead gate", "md_docs_2utilities_2latrec.html#autotoc_md721", null ]
    ] ],
    [ "Contributing", "md_CONTRIBUTING.html", [
      [ "Pull Request Process", "md_CONTRIBUTING.html#autotoc_md754", null ],
      [ "Development Workflow", "md_CONTRIBUTING.html#autotoc_md755", [
        [ "For maintainers and existing collaborators", "md_CONTRIBUTING.html#autotoc_md756", null ],
        [ "For external contributors", "md_CONTRIBUTING.html#autotoc_md757", null ],
        [ "Merging (maintainers)", "md_CONTRIBUTING.html#autotoc_md758", null ]
      ] ],
      [ "Mandatory checks", "md_CONTRIBUTING.html#autotoc_md759", [
        [ "Issues", "md_CONTRIBUTING.html#autotoc_md760", null ],
        [ "Pull requests", "md_CONTRIBUTING.html#autotoc_md761", null ],
        [ "Licensing headers", "md_CONTRIBUTING.html#autotoc_md762", null ],
        [ "AI assistants", "md_CONTRIBUTING.html#autotoc_md763", null ],
        [ "Service Models and twin-repo coordination", "md_CONTRIBUTING.html#autotoc_md764", null ],
        [ "Specifications and their Word editions", "md_CONTRIBUTING.html#autotoc_md765", null ]
      ] ],
      [ "Code of Conduct", "md_CONTRIBUTING.html#autotoc_md766", [
        [ "Our Pledge", "md_CONTRIBUTING.html#autotoc_md767", null ],
        [ "Our Standards", "md_CONTRIBUTING.html#autotoc_md768", null ],
        [ "Our Responsibilities", "md_CONTRIBUTING.html#autotoc_md769", null ],
        [ "Scope", "md_CONTRIBUTING.html#autotoc_md770", null ],
        [ "Enforcement", "md_CONTRIBUTING.html#autotoc_md771", null ],
        [ "Attribution", "md_CONTRIBUTING.html#autotoc_md772", null ]
      ] ]
    ] ],
    [ "Topics", "topics.html", "topics" ],
    [ "Namespaces", "namespaces.html", [
      [ "Namespace List", "namespaces.html", "namespaces_dup" ],
      [ "Namespace Members", "namespacemembers.html", [
        [ "All", "namespacemembers.html", null ],
        [ "Functions", "namespacemembers_func.html", null ],
        [ "Variables", "namespacemembers_vars.html", null ],
        [ "Typedefs", "namespacemembers_type.html", null ],
        [ "Enumerations", "namespacemembers_enum.html", null ],
        [ "Enumerator", "namespacemembers_eval.html", null ]
      ] ]
    ] ],
    [ "Classes", "annotated.html", [
      [ "Class List", "annotated.html", "annotated_dup" ],
      [ "Class Index", "classes.html", null ],
      [ "Class Hierarchy", "hierarchy.html", "hierarchy" ],
      [ "Class Members", "functions.html", [
        [ "All", "functions.html", "functions_dup" ],
        [ "Functions", "functions_func.html", "functions_func" ],
        [ "Variables", "functions_vars.html", "functions_vars" ],
        [ "Typedefs", "functions_type.html", null ],
        [ "Enumerations", "functions_enum.html", null ],
        [ "Enumerator", "functions_eval.html", null ],
        [ "Related Symbols", "functions_rela.html", null ]
      ] ]
    ] ],
    [ "Files", "files.html", [
      [ "File List", "files.html", "files_dup" ],
      [ "File Members", "globals.html", [
        [ "All", "globals.html", "globals_dup" ],
        [ "Functions", "globals_func.html", null ],
        [ "Variables", "globals_vars.html", null ],
        [ "Typedefs", "globals_type.html", null ],
        [ "Enumerations", "globals_enum.html", null ],
        [ "Enumerator", "globals_eval.html", null ],
        [ "Macros", "globals_defs.html", null ]
      ] ]
    ] ]
  ] ]
];

var NAVTREEINDEX =
[
"annotated.html",
"classlibe3_1_1E3Agent.html#ae83e11670746c340122772abda980fd1",
"classlibe3_1_1LockFreeQueue.html#a92b4111b3922838b34bfa6dc63f8095f",
"classlibe3_1_1SubscriptionManager.html#aaf3bc221436c8b0d776f2279d39b977c",
"dir_49e7e5549f7788f18d4d36203e214744.html",
"index.html#autotoc_md728",
"md_docs_2e2sm-dapp_205-semantics-and-constraints.html#autotoc_md137",
"md_docs_2e3sm_2l1-kpm_202-service-model-description.html#autotoc_md416",
"md_docs_2interop.html#autotoc_md697",
"structe3__c__service__model__desc__t.html#a65ac0655b86ed6108a037262c6503747",
"structlibe3_1_1EncodedMessage.html#adf927515ff26f0955a6d8e51edb3cfe5",
"structlibe3_1_1UringE3Connector_1_1Conn.html#a721b2f00931d14cdce2755c56a720561",
"structlibe3_1_1e2sm__dapp_1_1e2sm__dapp__ctrl__msg__s_1_1ric__ctrl__msg__formats__c___1_1types__opts.html#a05b798ae84428246995f98fe8746edd7",
"structlibe3_1_1e2sm__dapp_1_1e2sm__dapp__ind__msg__s_1_1ric__ind__msg__formats__c__.html",
"structlibe3__e2sm__dapp__ctrl__style__t.html#a965ec168bf6d52e2fcbd23c51dd8eb85"
];

var SYNCONMSG = 'click to disable panel synchronization';
var SYNCOFFMSG = 'click to enable panel synchronization';
var LISTOFALLMEMBERS = 'List of all members';