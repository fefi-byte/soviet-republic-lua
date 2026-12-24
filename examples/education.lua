-- Education affects productivity (average of the workers present in a building).
rule{ target = "productivity", education_below = 1, mul = 0.6,  source = "Education: none" }
rule{ target = "productivity", education_min = 2,   mul = 1.15, source = "Education: university" }
