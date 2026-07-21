module dff_test (
    input  wire       clk,
    input  wire [7:0] d,
    output reg  [7:0] q
);
    always_ff @(posedge clk) begin
        q <= d;
    end
endmodule
