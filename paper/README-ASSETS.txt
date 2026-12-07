FIGURES AND TABLES FOR YOUR EXISTING LATEX PROJECT

Upload the figures/ and tables/ folders without changing their paths.
These are the seven tables (including workload definitions) and one benchmark chart. No new
index experiment was run. The chart PDF is the preferred vector asset; the
PNG is an optional alternative. Numerical values and captions are unchanged.

Add the following packages to your existing preamble if not already loaded:

  \usepackage{graphicx}
  \usepackage{booktabs}
  \usepackage{tabularx}

The figure float uses ACM's \Description accessibility command. The supplied
acmart class defines it. For another class, add this fallback if needed:

  \providecommand{\Description}[1]{}

Insert each complete float once, at the relevant place in your text:

  \input{tables/00-workloads}
  \input{tables/01-evidence-sets}
  \input{tables/02-datasets}
  \input{figures/point-operations}
  \input{tables/03-published-context}
  \input{tables/04-wiki-additional-workloads}
  \input{tables/05-dblp-build-memory-height}
  \input{tables/06-calibration-density}

These files already include table/figure environments, captions and labels.
Do not put them inside a second table/figure environment. The figure uses
figure* for two-column width and \textwidth for its PDF. Tables use one column.
If you upload only the image rather than the figure .tex, preserve the
caption's definitions of the dataset, trial range and locally measured results.

Cross-reference examples:
  Figure~\ref{fig:point}
  Table~\ref{tab:paper}
  Table~\ref{tab:mixed}

ASSET_MAP.csv lists all figure/table filenames and labels. Evidence CSVs are
in evidence/ in the full template, not required for compilation. Approximate
published Figure 8a values are context for different conditions; never label
them as our measurements. Primary, RCC, optimization and density studies
remain separate. Keep all existing units, limitations and N/A meanings.
