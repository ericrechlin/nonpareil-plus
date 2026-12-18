# HP-55 Statistics Programs: transcriptions

226: Program Library entries from the book on the literature site at hpcalc.org
(00055-90004 Rev. C, 5/75; the conventions are in ../README.md).

- Manual: `pacs/manuals-hp55/hp55-stat-en.pdf`
  (https://literature.hpcalc.org/community/hp55-stat-en.pdf), SHA-256
  `305811761fbfb47e6007a12c9d1c5d50a80c7426720306dbe7de9f18161b6f7c`.
  A community scan; book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | Example | Status |
|----|---------|-----------|-------|---------|--------|
| 01 | Permutation | 6-7 | 49 | page 7: 27P5 = 9687600.00; 73P4 = 26122320.00 | ok |
| 02 | Combination | 8-9 | 45 | page 9: 73C4 = 1088430.00; 27C5 = 80730.00 | ok |
| 03 | Bayes' Formula | 10-11 | 33 | page 11: P[E1/A] = .09 | ok |
| 04 | Probability of No Repetitions in a Sample | 12-13 | 29 | page 13: P = .98, .49, .04 (m = 365, n = 4, 23, 48) | ok |
| 05 | Gamma Function | 14-15 | 49 | page 15: Γ(5.25) = 35.21; Γ(8) = 5040.00; Γ(3.34) = 2.80 | ok |
| 06 | Incomplete Gamma Function | 16-17 | 35 | page 17: γ(1, 2) = .86; γ(1, .1) = .10 | ok |
| 07 | Error Function and Complementary Error Function | 18-19 | 49 | page 19: erf(1.34) = .94; erfc(1.34) = .06 | ok |
| 08 | Random Number Generator | 20-21 | 30 | page 21: all 16 published outputs from seed 0 | ok |
| 09 | Mean, Standard Deviation, Standard Error for Grouped Data | 22-23 | 47 | page 23: mean 7.92, standard deviation 7.52, standard error 1.77 | ok |
| 10 | Geometric Mean | 24-25 | 36 | page 25: geometric mean 5.87 | ok |
| 11 | Harmonic Mean | 26-27 | 36 | page 27: harmonic mean 4.40 | ok |
| 12 | Generalized Mean | 28-29 | 47 | page 29: M(2) = 11.00 | ok |
| 13 | Moving Average | 30-31 | 46 | page 31: all seven averages and totals for a six-point window | ok |
| 14 | Covariance and Correlation Coefficient | 32-33 | 28 | page 33: correlation −.96, sample covariance −354.14, population covariance −303.55 | ok |
| 15 | Moments, Skewness and Kurtosis | 34-36 | 49 | page 36: mean 4.21, central moments 1.39, .39 and 5.49, skewness .24, kurtosis 2.84 | ok |
| 16 | Standard Errors for Linear Regression | 37-39 | 49 | page 39: intercept 121.04, slope −1.03, standard errors 6.34, 7.47 and .14 | ok |
| 17 | Partial Correlation Coefficients | 40-41 | 35 | page 41: −.96, .05 and .09 | ok |
| 18 | Standardized Scores | 42-43 | 23 | page 43: all eleven standardized scores and their rescaled values | ok |
| 19 | Normal Distribution | 44-45 | 49 | page 45: density and upper-tail area at 1.18 and 2.28 | ok |
| 20 | Inverse Normal Integral | 46-47 | 43 | page 47: upper-tail probabilities .12 and .05 give 1.18 and 1.65 | ok |
| 21 | Chi-Square Density Function | 48-49 | 49 | page 49: both density and gamma examples, including SCI 9 | ok |
| 22 | Chi-Square Distribution | 50-51 | 36 | page 51: cumulative probabilities .03 and .95 | ok |
| 23 | F Distribution | 52-54 | 49 | Q(4.21) = .05 and Q(2.25) = .10 | ok |
| 24 | t Distribution | 55-57 | 48 | I(2.201, 11) = .95 and I(2.75, 30) = .99 | ok |
| 25 | Bivariate Normal Distribution | 58-59 | 49 | f(1, 2) = .04 and f(−1, 1) = .30 | ok |
| 26 | Logarithmic Normal Distribution | 60-61 | 49 | median 2.72, mode 1.00, mean 4.48, variance 34.51, densities .02, .21, .24 | ok |
| 27 | Weibull Distribution Parameter Calculation | 62-63 | 45 | b = 1.95 and θ = 104.09 | ok |
| 28 | Binomial Distribution | 64-65 | 49 | f(0) = .02, f(4) = .22, P(4) = .90 | ok |
| 29 | Poisson Distribution | 66-67 | 49 | f(0) = .04, f(7) = .03, P(7) = .98 | ok |
| 30 | Negative Binomial Distribution | 68-69 | 49 | f(0) = .66, f(1) = .26, P(1) = .92, f(2) = .07, P(2) = .98 | ok |
| 31 | Hypergeometric Distribution | 70-72 | 49 | f(0) = .02, f(3) = .32, P(3) = .86, f(5) = .02, P(5) = 1.00 | ok |
| 32 | Multinomial Distribution | 73-75 | 49 | probabilities 1.274857927×10⁻⁴ and 1.688980098×10⁻⁶ | ok |
| 33 | Exponential Curve Fit | 76-78 | 46 | a = 3.45, b = −.58, r² = .98, ŷ(1.5) = 1.44 | ok |
| 34 | Logarithmic Curve Fit | 79-81 | 44 | a = −47.02, b = 41.39, r² = .98, ŷ(8) = 39.06, ŷ(14.5) = 63.67 | ok |
| 35 | Power Curve Fit | 82-84 | 48 | a = .03, b = 1.46, r² = .94, ŷ(18) = 1.76, ŷ(23) = 2.52 | ok |
| 36 | Analysis of Variance | 85-87 | 49 | group sums and all sums of squares, F = 3.79 | ok |
| 37 | Paired t Statistic | 88-89 | 32 | t = −7.16 with 4.00 degrees of freedom | ok |
| 38 | t Statistic for Two Means | 90-92 | 49 | x̄ = 106.25, ȳ = 92.50, t = 1.73 | ok |
| 39 | One Sample Test Statistics for the Mean | 93-95 | 28 | page 95: t = −.69 and z = −.57 | ok |
| 40 | Test Statistics for Correlation Coefficient | 96-97 | 49 | page 97: t = .65 and z = .64 | ok |
| 41 | Chi-Square Evaluation (Expected Values Equal) | 98-99 | 15 | page 99: χ² = 5.00 | ok |
| 42 | Chi-Square Evaluation (Expected Values Unequal) | 100-101 | 42 | page 101: χ² = 4.84 | ok |
| 43 | 2 x k Contingency Table | 102-103 | 47 | page 103: χ² = .02 and C = .03 | ok |
| 44 | 2 x 2 Contingency Table with Yates Correction | 104-105 | 49 | page 105: χ² = 3.33 | ok |
| 45 | Bartlett’s Chi-Square Statistic | 106-107 | 49 | page 107: χ² = .25 | ok |
| 46 | Behrens-Fisher Statistic | 108-109 | 44 | page 109: mean 106.25, standard error 5.88, d = 1.73 and θ = 47.88° | ok |
| 47 | Biserial Correlation Coefficient | 110-112 | 47 | page 112: r_b = .59, n = 9, a = .40 | ok |
| 48 | Spearman’s Rank Correlation Coefficient | 113-115 | 49 | page 115: r_s = .76 and z = 2.85 | ok |
| 49 | Differences Among Proportions | 116-117 | 49 | page 117: χ² = 6.47 and pooled proportion = .53 | ok |
| 50 | Kendall’s Coefficient of Concordance | 118-120 | 49 | page 120: W = .69 and χ² = 18.64 | ok |
| 51 | Kruskal-Wallis Statistic | 121-123 | 49 | page 123: N = 33.00, H = 2.29 | ok |
| 52 | Mann-Whitney Statistic | 124-125 | 49 | page 125: U = 66.00, z = 1.71 | ok |
| 53 | Mean-Square Successive Difference | 126-127 | 49 | page 127: n = 30, η = 2.81, z = −2.29 | ok |

The library includes all 53 entries in the manual’s table of contents.
