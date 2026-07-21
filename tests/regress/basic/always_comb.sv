module always_comb_test (
    input  wire [7:0] a,
    input  wire [7:0] b,
    output reg  [7:0] y1,
    output reg  [7:0] y2
);
    always_comb begin
        y1 = a & b;
        y2 = a | b;
    end
endmodule
