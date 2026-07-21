module generate_step;
    wire y;
    genvar i;
    generate
        for (i = 0; i < 1; i += 1) begin : gen
            assign y = 1;
        end
    endgenerate
endmodule
